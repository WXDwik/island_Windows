const HUB_ENDPOINT = "http://127.0.0.1:18900/hooks/event";
const AGGREGATE_SESSION_ID = "chatgpt-aggregate";
const ALARM_NAME = "chatgpt-aggregate-pulse";
const AGGREGATE_INTERVAL_MIN = 1;

const tabState = new Map();
let lastSentSignature = "";
let lastKnownOpenTabs = 0;

function isChatgptUrl(url) {
  if (!url) return false;
  return (
    url.startsWith("https://chatgpt.com/") ||
    url.startsWith("https://chat.openai.com/")
  );
}

async function postToHub(payload) {
  try {
    await fetch(HUB_ENDPOINT, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(payload),
    });
  } catch (_err) {
    // Adapter may be down; skip noisy logs in service worker.
  }
}

async function currentChatgptTabs() {
  const tabs = await chrome.tabs.query({});
  return tabs.filter((t) => isChatgptUrl(t.url));
}

function stateForTab(tabId) {
  const s = tabState.get(tabId);
  if (!s) {
    return {
      status: "idle",
      conversationId: "",
      title: "",
      updatedAt: Date.now(),
    };
  }
  return s;
}

async function sendAggregateState() {
  const tabs = await currentChatgptTabs();
  const openTabs = tabs.length;
  let inProgress = 0;
  const activeTitles = [];
  const allTitles = [];

  for (const t of tabs) {
    const s = stateForTab(t.id);
    if (s.title) allTitles.push(s.title);
    if (s.status === "thinking") {
      inProgress += 1;
      if (s.title) activeTitles.push(s.title);
    }
  }

  const status = inProgress > 0 ? "thinking" : "idle";
  const topic = (activeTitles[0] || allTitles[0] || "").slice(0, 80);
  let message = topic || `${openTabs} tabs open, ${inProgress} conversations in progress`;
  const signature = `${status}|${openTabs}|${inProgress}|${message}`;

  if (openTabs === 0 && lastKnownOpenTabs > 0) {
    await postToHub({
      source: "chatgpt-web",
      event: "closed",
      status: "closed",
      session_id: AGGREGATE_SESSION_ID,
      message: "ChatGPT tabs closed",
      requires_attention: false,
    });
    lastSentSignature = "";
    lastKnownOpenTabs = 0;
    return;
  }

  lastKnownOpenTabs = openTabs;
  if (openTabs === 0) return;
  if (signature === lastSentSignature) return;

  lastSentSignature = signature;
  await postToHub({
    source: "chatgpt-web",
    event: status === "thinking" ? "userpromptsubmit" : "idle",
    status,
    session_id: AGGREGATE_SESSION_ID,
    message,
    requires_attention: false,
  });
}

chrome.runtime.onInstalled.addListener(() => {
  chrome.alarms.create(ALARM_NAME, { periodInMinutes: AGGREGATE_INTERVAL_MIN });
  sendAggregateState();
});

chrome.runtime.onStartup.addListener(() => {
  chrome.alarms.create(ALARM_NAME, { periodInMinutes: AGGREGATE_INTERVAL_MIN });
  sendAggregateState();
});

chrome.alarms.onAlarm.addListener(async (alarm) => {
  if (alarm.name !== ALARM_NAME) return;
  await sendAggregateState();
});

chrome.runtime.onMessage.addListener((msg, sender) => {
  if (!msg || msg.type !== "CHATGPT_STATE") return;
  if (!sender.tab || typeof sender.tab.id !== "number") return;

  tabState.set(sender.tab.id, {
    status: msg.status || "idle",
    conversationId: msg.conversationId || "",
    title: msg.title || "",
    updatedAt: Date.now(),
  });

  sendAggregateState();
});

chrome.tabs.onRemoved.addListener((tabId) => {
  tabState.delete(tabId);
  sendAggregateState();
});

chrome.tabs.onUpdated.addListener((_tabId, changeInfo, tab) => {
  if (changeInfo.status === "complete" && isChatgptUrl(tab.url)) {
    sendAggregateState();
  }
});

chrome.tabs.onCreated.addListener(() => {
  sendAggregateState();
});

chrome.tabs.onActivated.addListener(() => {
  sendAggregateState();
});

(function () {
  let isAlive = true;

  function sanitizeTopic(raw) {
    let text = (raw || "").replace(/\s+/g, " ").trim();
    if (!text) return "";
    text = text.replace(/^\s*chatgpt\s*[-|:]\s*/i, "");
    text = text.replace(/\s*-\s*chatgpt\s*$/i, "");
    text = text.replace(/^new chat$/i, "");
    return text.trim().slice(0, 120);
  }

  function conversationIdFromUrl() {
    const m = window.location.pathname.match(/\/c\/([a-zA-Z0-9-]+)/);
    return m ? m[1] : "";
  }

  function normalizeText(s) {
    return (s || "").replace(/\s+/g, " ").trim();
  }

  function extractLatestUserPrompt() {
    const candidates = document.querySelectorAll(
      '[data-message-author-role="user"] [dir="auto"], [data-message-author-role="user"] .whitespace-pre-wrap'
    );
    if (!candidates || candidates.length === 0) return "";
    const last = candidates[candidates.length - 1];
    const text = normalizeText(last.textContent || "");
    return text.slice(0, 120);
  }

  function textFromNode(el) {
    if (!el) return "";
    const candidates = el.querySelectorAll(
      '[dir="auto"], span, div, p'
    );
    for (const c of candidates) {
      const t = sanitizeTopic(c.textContent || "");
      if (t) return t;
    }
    return sanitizeTopic(el.textContent || "");
  }

  function extractConversationTopicFromSidebar() {
    const conversationId = conversationIdFromUrl();
    const links = Array.from(document.querySelectorAll('aside a[href*="/c/"], nav a[href*="/c/"]'));
    if (links.length === 0) return "";

    if (conversationId) {
      for (const a of links) {
        const href = a.getAttribute("href") || "";
        if (href.includes(`/c/${conversationId}`)) {
          const t = textFromNode(a);
          if (t) return t;
        }
      }
    }

    const activeSelectors = [
      'aside nav a[aria-current="page"]',
      'nav a[aria-current="page"][href*="/c/"]',
      'a[aria-current="page"][href*="/c/"]',
      'aside a.bg-token-sidebar-surface-secondary[href*="/c/"]',
      'aside a[data-state="open"][href*="/c/"]'
    ];
    for (const sel of activeSelectors) {
      const el = document.querySelector(sel);
      if (!el) continue;
      const t = textFromNode(el);
      if (t) return t;
    }
    return "";
  }

  function extractConversationTopic() {
    const sidebarTopic = extractConversationTopicFromSidebar();
    if (sidebarTopic) return sidebarTopic;

    const selectors = ['[data-testid="conversation-turn-title"]', 'main h1'];
    for (const sel of selectors) {
      const el = document.querySelector(sel);
      if (!el) continue;
      const topic = sanitizeTopic(el.textContent || "");
      if (topic) return topic;
    }

    const fromTitle = sanitizeTopic(document.title || "");
    if (fromTitle) return fromTitle;

    const prompt = sanitizeTopic(extractLatestUserPrompt());
    if (prompt) return prompt;
    return "";
  }

  function hasStopButton() {
    const selectors = [
      'button[aria-label*="Stop"]',
      'button[data-testid*="stop"]',
      'button[title*="Stop"]',
    ];
    for (const sel of selectors) {
      if (document.querySelector(sel)) return true;
    }
    const allButtons = Array.from(document.querySelectorAll("button"));
    return allButtons.some((b) => /stop generating/i.test(b.textContent || ""));
  }

  function hasErrorSignal() {
    const text = normalizeText(document.body.innerText || "");
    return /something went wrong|network error|error occurred/i.test(text);
  }

  let lastStatus = "";
  let lastTitle = "";

  function detectStatus() {
    if (hasErrorSignal()) return "error";
    if (hasStopButton()) return "thinking";

    const title = extractLatestUserPrompt();
    if (title) return "finish";
    return "idle";
  }

  function safeSendMessage(payload) {
    if (!isAlive) return;
    if (typeof chrome === "undefined" || !chrome.runtime || !chrome.runtime.id) {
      isAlive = false;
      return;
    }
    try {
      // Do not use callback here; callback + lastError often throws on hot-reload.
      chrome.runtime.sendMessage(payload);
    } catch (e) {
      const msg = String((e && e.message) || e || "");
      if (/context invalidated/i.test(msg)) {
        isAlive = false;
        return;
      }
      isAlive = false;
    }
  }

  function report() {
    if (!isAlive) return;
    const status = detectStatus();
    const title = extractConversationTopic();
    const conversationId = conversationIdFromUrl();

    const changed = status !== lastStatus || title !== lastTitle;
    if (!changed && status !== "thinking") return;

    lastStatus = status;
    lastTitle = title;
    safeSendMessage({
      type: "CHATGPT_STATE",
      status,
      title,
      conversationId,
    });
  }

  const observer = new MutationObserver(() => {
    try {
      report();
    } catch (_e) {
      // avoid uncaught errors from transient DOM/runtime races
    }
  });
  observer.observe(document.documentElement, {
    childList: true,
    subtree: true,
    attributes: true,
    characterData: false,
  });

  try {
    report();
  } catch (_e) {}

  const timer = setInterval(() => {
    if (!isAlive) {
      observer.disconnect();
      clearInterval(timer);
      return;
    }
    try {
      report();
    } catch (_e) {}
  }, 1500);
})();

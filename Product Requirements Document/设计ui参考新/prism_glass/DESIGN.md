# Design System Specification: The Ethereal Observer

## 1. Overview & Creative North Star
This design system is built for high-stakes desktop monitoring where precision meets clarity. The Creative North Star is **"The Ethereal Observer."** Unlike traditional dashboards that feel heavy and mechanical, this system treats data as a curated editorial experience. 

We move beyond the "template" look by utilizing intentional asymmetry, high-contrast typographic scales, and deep, atmospheric layering. The goal is to create a workspace that feels like a premium glass cockpit—airy enough to breathe, yet sharp enough to convey mission-critical information at a glance.

## 2. Colors & Surface Logic
The color strategy prioritizes functional transparency. We use a sophisticated palette to guide the eye without cluttering the cognitive load.

*   **Primary Action (#006ADC):** Used exclusively for high-intent interactions.
*   **Success (#10B981) & Warning (#F59E0B):** These are functional accents. Use them sparingly to highlight status, never for structural decoration.
*   **The "No-Line" Rule:** Standard 1px solid borders are prohibited for sectioning. Structural boundaries must be defined through background color shifts. For example, a `surface-container-low` section should sit on a `surface` background to create a natural, "borderless" division.
*   **Surface Hierarchy & Nesting:** Treat the UI as a series of physical layers. Use the `surface-container` tokens to "nest" importance:
    *   **Base Layer:** `surface` (#f8f9ff)
    *   **Main Content Area:** `surface-container-low` (#eff4ff)
    *   **Primary Floating Cards:** `surface-container-lowest` (#ffffff)
*   **The "Glass & Gradient" Rule:** For floating overlays or sidebars, use Glassmorphism. Combine `surface-container-lowest` at 80% opacity with a **32px backdrop blur**. 
*   **Signature Textures:** Apply a subtle linear gradient from `primary` (#0052ae) to `primary-container` (#006adc) on large action buttons or primary data visualizations to provide a sense of "soul" and depth.

## 3. Typography
We utilize **Inter** with a global tracking of **-0.02em** to create a dense, professional, and custom-tailored feel.

*   **Display & Headlines:** Use `display-lg` and `headline-md` for high-level metrics. The large scale against ample white space creates an editorial, high-end feel.
*   **Functional Labels:** `label-md` and `label-sm` are the workhorses of the monitoring system. They should always use `on-surface-variant` (#414753) to remain legible but secondary to the data itself.
*   **Hierarchy through Scale:** Instead of bolding everything, use the jump between `title-lg` and `body-sm` to create clear information architecture. 

## 4. Elevation & Depth
In this system, depth is a functional tool, not just an aesthetic choice. We avoid the "flat" look of basic SaaS products.

*   **Tonal Layering:** Achieve "lift" by stacking surface tiers. A `surface-container-high` card placed on a `surface-container-low` background creates a perceived elevation of 2-4dp without using a single shadow.
*   **Ambient Shadows:** When a "floating" effect is required (e.g., a critical alert or a context menu), use a multi-layered shadow. The shadow must be low-opacity (4%-8%) and tinted with the `on-surface` color (#0b1c30) to mimic natural light.
*   **The "Ghost Border" Fallback:** If a border is required for accessibility in data-dense tables, use the **Ghost Border**: the `outline-variant` token at 20% opacity. Never use 100% opaque borders for containers.
*   **Backdrop Integration:** Use the **32px backdrop blur** on all `surface-container-lowest` modal elements. This allows the colors of the underlying data to bleed through, ensuring the UI feels like a single, cohesive environment.

## 5. Components

### Buttons
*   **Primary:** High-radius (**8px**), Deep Blue gradient, with a soft 8% shadow of the primary color.
*   **Secondary:** Ghost style. No background, `outline-variant` (20% opacity) border, and `primary` text.
*   **Tertiary:** Text-only with -0.02em tracking, used for low-emphasis utility actions.

### Cards & Monitoring Containers
*   **Radius:** Large **16px to 24px** corners to soften the professional aesthetic.
*   **Separation:** No dividers. Use **vertical white space** (from the 16px/24px/32px scale) to separate content sections within a card.
*   **Nesting:** Small data "chips" inside a card should use a slightly darker or lighter surface token than the parent card to define their boundaries.

### Input Fields
*   **Styling:** `surface-container-lowest` background with a 1px Ghost Border.
*   **States:** On focus, the Ghost Border transitions to `primary` (#006ADC) with a 4px soft outer glow (bloom).

### Data Visualizations (App Specific)
*   **Precision Lines:** Internal graph axes are the only place where the 1px `#E5E7EB` border is permitted. This communicates mathematical precision.
*   **Point Markers:** Use `primary` for data points, with a `surface` halo to "knock out" the line behind the point, maintaining a clean look.

## 6. Do's and Don'ts

### Do
*   **Do** use asymmetrical layouts. Place a large headline on the left with a cluster of small metrics on the right to break the "grid" feel.
*   **Do** prioritize "Airy" spacing. If a section feels crowded, increase the padding to the next step in the scale (e.g., from 24px to 32px).
*   **Do** use `on-surface-variant` for all non-essential text to keep the interface from feeling "heavy."

### Don't
*   **Don't** use 100% opaque grey borders for containers. It kills the "Transparency" and "Airy" keywords.
*   **Don't** use pure black for shadows. Always tint shadows with the `on-surface` Navy-Slate blue.
*   **Don't** use standard 4px or 6px radiuses. This system demands the bold, premium feel of **16px+** for major containers.
*   **Don't** use dividers between list items. Use tonal shifts or generous padding to define rows.
# Design System Specification: Windows Task Monitoring

## 1. Overview & Creative North Star
### Creative North Star: "The Aerated Workspace"
This design system moves away from the dense, cluttered utility patterns typical of Windows legacy software. Instead, it treats task monitoring as a high-end editorial experience. We are building a "Digital Sanctuary"—a space where transparency, light, and motion convey the health of a system without overwhelming the user.

By leveraging **intentional asymmetry**, **glassmorphism**, and **tonal depth**, we move beyond "standard UI." The goal is to make the user feel like they are looking through a clean window at their data, rather than staring at a spreadsheet. We prioritize negative space as a functional tool to reduce cognitive load.

---

## 2. Color & Surface Architecture
The color palette is rooted in high-chroma accents set against a clinical, sophisticated neutral base. 

### The "No-Line" Rule
Standard 1px solid borders are strictly prohibited for sectioning. Structural boundaries must be defined through **Background Tonal Shifts**. For example, a `surface-container-low` card sits on a `surface` background. The change in hex value is the border.

### Surface Hierarchy & Nesting
Treat the UI as a series of physical layers—like stacked sheets of fine paper or frosted glass.
- **Level 0 (Base):** `surface` (#F9F9F9) – The canvas.
- **Level 1 (Sections):** `surface-container-low` (#F3F3F3) – Large architectural blocks.
- **Level 2 (Cards/Islands):** `surface-container-lowest` (#FFFFFF) – The primary focus areas. This "pops" against the grey base.
- **Level 3 (Interactive):** `surface-container-high` (#E8E8E8) – Hover states and pressed surfaces.

### The Glass & Gradient Rule
To achieve a signature premium feel, use **Glassmorphism** for floating "Islands" (e.g., sidebars or floating taskbars).
- **Surface:** `surface_variant` at 70% opacity.
- **Effect:** `backdrop-filter: blur(20px)`.
- **Signature Gradient:** For primary CTAs or critical status summaries, use a subtle linear gradient: `primary` (#0052ae) to `primary_container` (#006adc). This adds "soul" and depth that flat color cannot provide.

---

## 3. Typography
We utilize **Inter** to bridge the gap between high-end editorial and technical precision.

- **Display (The Statement):** Use `display-lg` for dashboard summaries (e.g., "98% Efficiency"). Set letter-spacing to `-0.02em` to feel tighter and more premium.
- **Headlines:** `headline-sm` should be used for section titles. Do not center them; use left-aligned, asymmetrical placement to drive the editorial look.
- **Labels:** `label-md` and `label-sm` are for technical metadata. These should be set in `on_surface_variant` (#414753) to keep the visual noise low.

**Typography as Hierarchy:** Instead of making text "bold" to show importance, use the scale. A `title-lg` in a light weight often feels more authoritative and "designer-made" than a heavy small font.

---

## 4. Elevation & Depth
Depth is conveyed through **Tonal Layering** rather than structural lines.

- **The Layering Principle:** Avoid shadows on static items. Place a `surface-container-lowest` card on a `surface-container-low` background. This creates a soft, natural lift.
- **Ambient Shadows:** For floating elements (modals, tooltips), use extra-diffused shadows:
    - **Y-offset:** 8px, **Blur:** 24px.
    - **Color:** `on_surface` at 6% opacity. This mimics natural light rather than a "drop shadow" effect.
- **The "Ghost Border" Fallback:** If a border is required for accessibility (e.g., in input fields), use a **Ghost Border**: `outline-variant` (#C1C6D6) at 20% opacity. Never use 100% opaque borders.

---

## 5. Components

### Cards & Lists
- **Rule:** Forbid divider lines. 
- **Style:** Separate list items using 8px of vertical white space or by alternating background tiers (`surface-container-low` vs `surface`).
- **Rounding:** Use `lg` (1rem/16px) for main containers and `md` (0.75rem/12px) for nested elements.

### Buttons
- **Primary:** Gradient fill (`primary` to `primary_container`) with `on_primary` text. Shape: `full` (pill).
- **Secondary:** `surface-container-highest` background. No border.
- **Tertiary:** Ghost style. No background, `primary` text. Focus state uses a soft `primary_fixed` glow.

### Status Indicators (Chips)
Use high-vibrancy tokens for status, but keep the backgrounds soft:
- **Thinking (Blue):** `primary` icon on `primary_fixed` background.
- **Finish (Green):** Use `secondary` variants for a sophisticated green-blue tech feel.
- **Attention (Amber):** `tertiary` text on `tertiary_fixed`.
- **Error (Red):** `error` text on `error_container`.

### Input Fields
- **Base:** `surface-container-lowest` background.
- **Indicator:** Instead of a full border, use a 2px bottom-bar in `primary` only when the field is focused. This keeps the "clean" Windows look.

---

## 6. Do's and Don'ts

### Do:
- **Use "Breathing Room":** If you think a section needs more space, double it. Negative space is a luxury.
- **Embrace Asymmetry:** Align high-level stats to the left and technical logs to the right with varying column widths.
- **Contextual Transparency:** Use backdrop blurs for overlaying elements to maintain the user's sense of place in the app.

### Don't:
- **No Heavy Dividers:** Never use a dark grey line to separate content. It breaks the "Aerated" feel.
- **No Pure Black:** Use `on_surface` (#1A1C1C) for text. Pure black is too aggressive for this light, glass-centric system.
- **No Default Corners:** Never use 0px or 4px corners. Everything must feel soft and approachable (12px minimum).
- **Avoid Flatness:** If a section feels "dead," add a subtle 2% opacity gradient or a glassmorphism layer.
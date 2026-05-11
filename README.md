# XBRL Model Editor — Foxit PDF Plugin

Copyright © 2026 Exbee Ltd. All rights reserved.

Licensed under the Apache License, Version 2.0 (the "License"); you may not use
this software except in compliance with the License. You may obtain a copy of
the License at

    https://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software distributed
under the License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
CONDITIONS OF ANY KIND, either express or implied. See the License for the
specific language governing permissions and limitations under the License.

---

A Foxit PDF Reader/Editor plugin that links XBRL financial-report facts to their source locations in a tagged PDF filing. Load an XBRL OIM JSON factset alongside the corresponding PDF, browse the fact list in a side panel, and see each fact outlined directly on the PDF page.

---

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Architecture](#architecture)
- [Project Structure](#project-structure)
- [Data Model](#data-model)
  - [Factset JSON](#factset-json)
  - [Model Index JSON](#model-index-json)
- [How It Works](#how-it-works)
  - [Plugin Startup](#plugin-startup)
  - [Loading a Factset](#loading-a-factset)
  - [Rect-Cache Pipeline](#rect-cache-pipeline)
  - [Cube / Network Filter UI](#cube--network-filter-ui)
  - [Drawing Overlays](#drawing-overlays)
  - [Navigation](#navigation)
- [Building](#building)
- [Deployment](#deployment)
- [Legacy MFC File Notes](#legacy-mfc-file-notes)
- [Design Decisions](#design-decisions)
- [Known Limitations & Future Work](#known-limitations--future-work)

---

## Overview

XBRL (eXtensible Business Reporting Language) financial filings consist of two artifacts that are normally separate:

1. **A tagged PDF** (the human-readable filing, e.g. an SEC 10-K), where each piece of text is tagged with a Marked Content ID (MCID) inside the PDF structure tree.
2. **An XBRL OIM JSON factset**, which records each financial fact together with its value, dimensions (concept, entity, period, unit), and PDF locators (`xbrl:pdfPage` / `xbrl:pdfMcid`) that map it back to the source text.

This plugin bridges the two: it reads the factset, resolves every fact's locator to a rectangle on the PDF page using Foxit's page-object and content-mark APIs, and renders colour-coded outlines directly over the PDF while the user browses or edits the report.

---

## Features

| Feature | Description |
|---|---|
| **Fact browser panel** | Left-side panel lists all facts with human-readable labels, values, concept, entity, period, and unit. |
| **Cube / network filter** | Collapsible accordion above the fact tree lets the user subset the visible facts by an XBRL **cube** (e.g. balance sheet) or **network** (e.g. cash flows). A movable splitter resizes the filter vs. fact-tree areas. |
| **Active-filter bar** | When a filter is active, a label shows `Cube: <name>  (N facts)` (or `Network: ...`) with a **Clear** button. The fact tree header reads `Facts (X of N)`. |
| **Model index** | Optional XBRL model index JSON applies display labels to concept names across the whole fact list. |
| **Fact details pane** | Selecting a fact shows a scrollable details panel: concept label and QName (both when they differ), all XBRL dimensions ordered by core axes first, the extracted PDF text value (or factset JSON value as fallback), and a PDF locator summary. |
| **PDF overlay** | All facts that have PDF locators are outlined in **red** on the relevant page; the currently selected fact is outlined in **blue**. |
| **Click-to-select** | Clicking on an outlined region in the PDF selects the corresponding fact(s) in the panel. |
| **Navigate to fact** | "Show on PDF" scrolls and positions the PDF view to the selected fact without changing zoom. |
| **Fact navigation** | Previous / Next buttons walk through the fact list and synchronise the PDF view. |
| **Inline value editing** | For facts whose value appears verbatim in the factset JSON, the value can be edited and saved back to the file. |
| **Save factset** | Modified factsets can be saved back to disk as UTF-8 JSON. |

---

## Architecture

```
┌─────────────────────────────────────────────────────┐
│  Foxit PDF Reader / Editor (host application)       │
│                                                     │
│  ┌──────────────────────────┐                       │
│  │  XbrlModel.fpi (plugin)  │                       │
│  │                          │                       │
│  │  CXbrlModelApp           │  DLL entry / plugin   │
│  │  PIImportReplaceAndRegister  registration        │
│  │                          │                       │
│  │  CXbrlModelToolHandler   │  Panel-view lifecycle │
│  │                          │                       │
│  │  CNavPage  ◄─────────────┼─ Left panel UI (MFC) │
│  │    │  m_factset           │                       │
│  │    │  m_mcidFactMap       │  page→mcid→facts      │
│  │    │  m_pageFactCache     │  page→[FactRect]      │
│  │    │  m_mcidText          │  page→mcid→text       │
│  │    └──► BuildPageRects    │  MCID→page coords     │
│  │                          │                       │
│  │  XbrlPdfTool  ◄──────────┼─ Custom draw tool     │
│  │    OnDraw()              │  paints outlines      │
│  │    OnLButtonDown()       │  hit-tests clicks     │
│  │    OnDidParsePage()      │  triggers rect build  │
│  │                          │                       │
│  │  XbrlFactsetDocument     │  JSON parse / write   │
│  │  XbrlModelIndex          │  label lookup         │
│  └──────────────────────────┘                       │
└─────────────────────────────────────────────────────┘
```

The plugin is a Win32 MFC DLL (`.fpi`) loaded by Foxit at startup. It registers a **panel view** (the fact browser) and a **custom tool** (the overlay painter). These two components share a `CNavPage` instance per open document.

---

## Project Structure

```
XbrlModel/
├── XbrlModelFoxit.sln          Visual Studio solution
├── XbrlModel.vcxproj           Win32 MFC DLL project
│
├── XbrlModel.cpp / .h          DLL entry, CXbrlModelApp, PIImportReplaceAndRegister
├── xbrlmodeltoolhander.cpp/.h  Panel-view callback registration (FR_PanelView)
├── xbrlmmodelpanelview.cpp/.h  Panel view container
├── xbrlmodel_operation.cpp/.h  Utility / operation helpers
│
├── NavPage.cpp / .h            ★ Core UI panel — fact tree, rect cache, navigation
├── XbrlPdfTool.cpp / .h        ★ Custom Foxit tool — drawing, click handling
├── XbrlOimJson.cpp / .h        ★ Factset & model-index JSON parser / writer
│
├── StdAfx.h / .cpp             Precompiled headers (MFC + Foxit SDK includes)
├── resource.h / XbrlModel.rc   MFC resources
├── XbrlModel.def               DLL export definitions
└── InstallXbrlModel.xml        Foxit plugin installation manifest
```

---

## Data Model

### Factset JSON

The plugin reads XBRL OIM JSON files with the following structure:

```jsonc
{
  "xbrlModel": {
    "facts": {
      "<fact-id>": {
        "factDimensions": {
          "xbrl:concept": "us-gaap:DocumentType",
          "xbrl:entity":  "0000320193",
          "xbrl:period":  "2025-09-27",
          "xbrl:unit":    null
        },
        "factValue": "10-K",
        "valueSources": [
          {
            "xbrl:pdfPage": 1,
            "xbrl:pdfMcid": 42
          }
        ]
      }
    }
  }
}
```

Key locator fields:

| Field | Type | Description |
|---|---|---|
| `xbrl:pdfPage` | integer | 1-based page number in the PDF |
| `xbrl:pdfMcid` | integer or array | MCID(s) on that page that contain the fact's source text |

A single fact may span multiple MCIDs (e.g. a value split across two text runs), or one MCID may be referenced by multiple facts.

### Model Index JSON

An optional companion file maps XBRL concept URIs to human-readable display labels:

```jsonc
{
  "labels": {
    "us-gaap:DocumentType": { "xbrl:label": "Document Type" }
  }
}
```

When loaded, `ApplyModelLabels()` replaces raw concept names in the fact list with these labels.

The model index also drives the **cube/network filter UI**:

| Section | Source in model JSON | Purpose |
|---|---|---|
| `cubes` | `cubes[].cubeName` and the `xbrl:concept` dimension's `domainName` | A cube + its concept-domain define a taxonomy subset (e.g. balance sheet). Members are pulled from the linked `domains[].relationships`. |
| `networks` | `networks[].networkName` and `relationships[]` | A network's relationships supply source/target concept qnames; the union forms the network's concept set. |
| `labels` | `labels[]` | Provides display labels for cubes, networks, and concepts. When a cube/network has no label entry, the local part of its qname (`prefix:Name` → `Name`) is shown as a fallback. |

`XbrlModelIndex` exposes `cubeConcepts[name]` and `networkConcepts[name]` (sets of concept qnames) plus `CubeFactCount()` / `NetworkFactCount()` helpers used to render the badge counts in the filter accordion.

---

## How It Works

### Plugin Startup

`PIImportReplaceAndRegister()` is called by Foxit when the plugin loads. It:

1. Registers the `FR_PanelView` callbacks (`CXbrlModelToolHandler`) so Foxit creates the left panel.
2. Calls `XbrlPdfTool::Register()` to create a named custom tool (`"XbrlModelHighlight"`).

### Loading a Factset

When the user clicks **Load Factset**:

1. `XbrlFactsetDocument::LoadFromFile()` reads the UTF-8 JSON and calls `Parse()`.
2. `Parse()` walks `xbrlModel.facts`, populates `m_facts` (vector of `XbrlFactRecord`), and calls `ParsePdfLocators()` for each fact to extract `xbrl:pdfPage` / `xbrl:pdfMcid` into `XbrlPdfLocator` entries.
3. `NavPage` refreshes the tree control, calls `RebuildPageFactCache()`, and auto-activates `XbrlPdfTool` so drawing begins immediately.

### Rect-Cache Pipeline

Fact rectangles are computed **lazily and asynchronously** to avoid blocking Foxit's rendering thread:

```
RebuildPageFactCache()
  │  Builds m_mcidFactMap (page → mcid → fact indices) — pure data, no SDK calls.
  │  Posts WM_XBRL_BUILD_PAGE_RECTS for each currently visible page.
  ▼
OnBuildPageRects(pageIndex)         [UI thread, WM_APP+1]
  │  Acquires the FR_PageView for that page index.
  │  Calls FRPageViewGetPage() to get the FPD_Page.
  ▼
BuildPageRectsFromPDPage(pageIndex, page)
  │  Iterates all page objects via FPDPageGetFirstPageObject / GetNextPageObject.
  │  Recurses into FPD_PAGEOBJ_FORM (Form XObjects) with accumulated matrix.
  │  For each text/image/path object:
  │    Calls FPDContentMarkNew() + FPDPageObjectGetContentMark() safely.
  │    Reads MCID via FPDContentMarkGetMCID().
  │    Looks up mcid in m_mcidFactMap[pageIndex].
  │    If found, transforms FPDPageObjectGetBBox() through the CTM → page coords.
  │    Stores result in m_pageFactCache[pageIndex] as a FactRect.
  ▼
XbrlPdfTool::OnDraw() reads m_pageFactCache and paints the overlays.
```

`XbrlPdfTool::OnDidParsePage()` is a Foxit page-parse callback. When the user scrolls to a new page, Foxit parses it and this callback fires, posting another `WM_XBRL_BUILD_PAGE_RECTS` to ensure newly visible pages get their rects built.

As a belt-and-suspenders measure, `XbrlPdfTool::OnDraw()` also checks whether each visible page already has a cache entry. If not — for example, page 1 which Foxit may have parsed before the factset was loaded — it posts a fresh `WM_XBRL_BUILD_PAGE_RECTS` message. Once the message is processed the next repaint picks up the outlines. An entry is always written to `m_pageFactCache` (even if empty) so this request fires only once per page per session.

During `BuildPageRectsFromPDPage`, while collecting bounding rects for each MCID, the same traversal also extracts the unicode text of every tagged text object via `FPDTextObjectGetCharInfo` and `FPDFontUnicodeFromCharCode`. The results are stored in `m_mcidText[pageIndex][mcid]` and used by the fact details pane (see [Fact Details Pane](#fact-details-pane)).

### Cube / Network Filter UI

The left panel layout, top to bottom, is:

```
+------------------------------------+
| Load facts | Load model | Save as |   toolbar (always visible)
+------------------------------------+
| v CUBES                            |
|   Statement of Operations    [42]  |   CFilterPanel
|   Balance Sheet              [31]  |    - owner-drawn accordion
| v NETWORKS                         |    - vertical scrollbar
|   Cash Flow Disclosures      [18]  |    - row badges show fact counts
+====================================+   <- CFilterSplitter (drag to resize)
| Cube: Balance Sheet (31 facts) [x] |   active-filter bar (only when filtered)
| Facts (31 of 1,204)                |   always-visible header
| +--------------------------------+ |
| | <fact tree>                    | |   CMyTreeCtrl (filtered subset)
| +--------------------------------+ |
+------------------------------------+
| <fact details / value editor>      |
| Update / Show on PDF               |
| PDF Select / Prev / Next           |
+------------------------------------+
```

Key classes:

- **`CFilterPanel`** — a `CWnd` that renders cubes and networks as collapsible sections with active-row styling and per-row fact-count badges. It uses double-buffered painting (`CPaintDC` + memory `CDC`/`CBitmap` + `BitBlt`) to eliminate flicker, and has its own `WS_VSCROLL` so the list never pushes the lower controls off-screen. Clicking a section header toggles its collapsed state; clicking an item activates that filter and notifies the parent through `WM_COMMAND(IDC_FILTER_PANEL, BN_CLICKED)`.
- **`CFilterSplitter`** — a 6 px high splitter handle below the filter panel. Dragging it sets `CNavPage::m_userFilterHeight`, which `OnSize` honours on the next layout pass. The cursor changes to `IDC_SIZENS` while the user is over it.
- **`CNavPage::ApplyFilter`** — converts the filter panel's active selection into a set of fact indices: it takes the cube's or network's concept-set from the model index, intersects with `m_conceptFactMap` (built from the loaded factset), and calls `CMyTreeCtrl::RefreshFacts(&allowed)` so only the matching facts appear in the tree. The PDF overlays and click pipeline are unchanged — filtering only affects what's listed in the panel.

### Drawing Overlays

`XbrlPdfTool::OnDraw()` is called by Foxit on every frame repaint while the tool is active:

- Obtains the `FR_PageView` from the `FR_WinPort`.
- Gets the current page index and calls `CNavPage::GetFactRectsForPage(pageIndex)`.
- Converts each `FS_FloatRect` (PDF page coordinates) to device coordinates via `FRPageViewPageRectToDevice()`.
- Draws a **red** outline (pen width 2) for unselected facts.
- Draws a **blue** outline (pen width 3) for facts in `m_clickedFactIndices` (user-selected via PDF click or panel selection).

### Fact Details Pane

When the user selects a fact in the tree or clicks a PDF region, `RefreshDetails()` / `RefreshClickedFactDetails()` formats a multi-line description into a scrollable read-only `CEdit` control (`WS_VSCROLL | ES_MULTILINE | ES_READONLY`):

| Field | Source | Notes |
|---|---|---|
| **Fact** | `XbrlFactRecord::name` | The fact's unique identifier |
| **Concept** | `fact.label` (if distinct) + `fact.concept` (QName) | When the display label differs from the local QName part both are shown on consecutive lines |
| **Dimensions** | `fact.dimensions` (all `factDimensions` key/value pairs) | Ordered: `xbrl:entity`, `xbrl:period`, `xbrl:unit`, `xbrl:language`, then any taxonomy-defined dimensions. `xbrl:concept` is omitted here because it is already shown as **Concept** above |
| **Value** | MCID text from `m_mcidText` if available, else `fact.value` from the factset JSON | Mirrors `model-pdf-viewer.html`: MCID-derived text is preferred because it reflects what appears in the PDF; the JSON value is used as a fallback when no text has been extracted yet |
| **PDF** | `fact.locators` | Summary of page / MCID locators (e.g. `p3/mcid12, p3/mcid13`) |

The pane has a default height of 220 px and can be resized by dragging the splitter above it.

### Navigation

**Panel → PDF** (`ShowSelectedFactOnPdf` / `NavigateToFact`):

1. Finds the first locator of the selected fact.
2. If the target is on a different page, calls `FRDocViewGotoPageView()` to change pages.
3. Uses `FRDocViewGotoPageViewByPoint()` to scroll to the fact's rectangle without changing the zoom level.

**PDF → Panel** (`XbrlPdfTool::OnLButtonDown`):

1. Converts the device click point to page coordinates.
2. Calls `CNavPage::HitTestPage()` which checks the click against all `FactRect` entries for the page.
3. Calls `CNavPage::OnPdfFactsClicked()` which updates `m_clickedFactIndices`, scrolls the tree to the first matching fact, and refreshes the detail display.

---

## Building

### Prerequisites

- **Visual Studio 2022** (v145 toolset) with Desktop C++ workload
- **Foxit PDF SDK for Windows Plugin** with the expected `../../include` and `../../lib` layout relative to this sample
- **MFC** support enabled in the Visual Studio installation

### Build Steps

1. Open `XbrlModelFoxit.sln` in Visual Studio.
2. Select configuration **Debug|x86**, **Release|x86**, **Debug|x64**, or **Release|x64**.
3. Build the solution.

Plugin output is generated inside the repo at:

- `dist/plugins/<Platform>/<Configuration>/XbrlModelDemo.fpi`
- `dist/plugins/<Platform>/<Configuration>/InstallXbrlModel.xml`

The post-build step also signs `XbrlModelDemo.fpi` using `res/frdpisdkey.txt`.

---

## Deployment

For standalone installation into Foxit:

1. Copy `XbrlModelDemo.fpi` to `<FoxitInstallDir>\plugins\`.
2. Copy `InstallXbrlModel.xml` alongside it.
3. Start Foxit PDF Reader/Editor.

---

## Legacy MFC File Notes

The original AppWizard notes from `ReadMe.txt` are retained here for reference:

- `XbrlModel.h` / `XbrlModel.cpp`: main DLL app class (`CXbrlModelApp`)
- `XbrlModel.rc`, `res/XbrlModel.rc2`, `Resource.h`: Windows resources
- `StdAfx.h` / `StdAfx.cpp`: precompiled headers
- `XbrlModel.def`: DLL export definitions

---

## Design Decisions

- PDF content is treated as read-only.
- Rectangle extraction is deferred to UI-thread message processing.
- Form XObject recursion is used so nested content is highlighted correctly.
- Navigation preserves zoom level.

---

## Known Limitations & Future Work

| Area | Status |
|---|---|
| Character-range sub-MCID highlighting | Planned |
| Multi-page fact spanning | Highlighted per page, no spanning indicator |
| Fact editing | Only direct JSON-backed values are editable |
| Foxit version compatibility | Tested mainly on Foxit PDF Editor 13.x SDK |
| Dark mode / high-DPI | Overlay styling is currently fixed |
| XBRL inline (iXBRL) HTML | Not currently parsed |
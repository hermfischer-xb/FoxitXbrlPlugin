// Copyright (c) 2026 Exbee Ltd. All rights reserved.
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     https://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "StdAfx.h"
#include "XbrlPdfTool.h"
#include "NavPage.h"
#include <algorithm>

namespace
{
    FR_Tool s_Tool = NULL;
    bool s_Active = false;
}

// ---------------------------------------------------------------------------
// Page-parse callback: fired by Foxit after it fully parses a page.
// This is the ONLY place we walk FPD_Page objects â€” completely outside render.
// ---------------------------------------------------------------------------
static void OnDidParsePage(FS_LPVOID /*clientData*/, FR_PageView pv, FS_BOOL /*bPageVisible*/)
{
    if (pv == NULL)
    {
        return;
    }
    FR_Document doc = FRPageViewGetDocument(pv);
    if (doc == NULL)
    {
        return;
    }
    const int pageIndex = FRPageViewGetPageIndex(pv);
    CString dbg;
    dbg.Format(L"[XBRL] OnDidParsePage: page %d\n", pageIndex);
    OutputDebugStringW(dbg);
    // Post to each matching NavPage's UI thread window â€” never walk page
    // objects here because we may be on Foxit's render/parse thread.
    std::vector<CNavPage*> pages = CNavPage::GetAllNavPages();
    for (CNavPage* nav : pages)
    {
        if (nav && nav->GetFRDoc() == doc && nav->GetSafeHwnd() != NULL)
        {
            ::PostMessage(nav->GetSafeHwnd(), WM_XBRL_BUILD_PAGE_RECTS,
                          static_cast<WPARAM>(pageIndex), 0);
            break;
        }
    }
}

FR_Tool XbrlPdfTool::GetTool() { return s_Tool; }
bool XbrlPdfTool::IsActive() { return s_Active; }

void XbrlPdfTool::Register()
{
    if (s_Tool != NULL)
    {
        return;
    }
    FR_ToolCallbacksRec tc;
    memset(&tc, 0, sizeof(tc));
    tc.lStructSize = sizeof(FR_ToolCallbacksRec);
    tc.clientData = NULL;
    tc.FRToolOnInit       = &XbrlPdfTool::OnInit;
    tc.FRToolDestroy      = &XbrlPdfTool::OnDestroy;
    tc.FRToolOnActivate   = &XbrlPdfTool::OnActivate;
    tc.FRToolOnDeactivate = &XbrlPdfTool::OnDeactivate;
    tc.FRToolIsEnabled    = &XbrlPdfTool::IsEnabled;
    tc.FRToolOnLButtonDown = &XbrlPdfTool::OnLButtonDown;
    tc.FRToolOnLButtonUp   = &XbrlPdfTool::OnLButtonUp;
    tc.FRToolOnMouseMove   = &XbrlPdfTool::OnMouseMove;
    tc.FRToolOnDraw        = &XbrlPdfTool::OnDraw;
    tc.FRToolIsProcessing  = &XbrlPdfTool::IsProcessing;
    tc.FRToolIsWndCapturing = &XbrlPdfTool::IsWndCapturing;

    s_Tool = FRToolNew(XBRL_PDF_TOOL_NAME, &tc);
    if (s_Tool)
    {
        FRAppRegisterTool(s_Tool);
    }

    // Register a page-event handler so we build MCID rect caches after Foxit
    // parses each page â€” never during render/scroll.
    static FR_PageEventCallbacksRec s_PageCB;
    memset(&s_PageCB, 0, sizeof(s_PageCB));
    s_PageCB.lStructSize = sizeof(s_PageCB);
    s_PageCB.clientData  = NULL;
    s_PageCB.FRPageViewOnDidParsePage = &OnDidParsePage;
    FRAppRegisterPageHandlerOfPDDoc(&s_PageCB);
}

void XbrlPdfTool::Activate()
{
    if (s_Tool == NULL)
    {
        return;
    }
    FRAppSetActiveTool(s_Tool, TRUE);
}

void XbrlPdfTool::Deactivate()
{
    // Switch back to the built-in hand tool.
    FR_Tool hand = FRAppGetToolByName("HandTool");
    if (hand != NULL)
    {
        FRAppSetActiveTool(hand, TRUE);
    }
    s_Active = false;
}

void XbrlPdfTool::InvalidateAll()
{
    const int count = FRAppCountDocsOfPDDoc();
    for (int i = 0; i < count; ++i)
    {
        FR_Document doc = FRAppGetDocOfPDDoc(i);
        if (doc == NULL)
        {
            continue;
        }
        FR_DocView dv = FRDocGetCurrentDocView(doc);
        if (dv != NULL)
        {
            FRDocViewDrawNow(dv);
        }
    }
}

static CNavPage* FindNavPageForDoc(FR_Document doc)
{
    if (doc == NULL)
    {
        return NULL;
    }
    std::vector<CNavPage*> pages = CNavPage::GetAllNavPages();
    for (CNavPage* p : pages)
    {
        if (p && p->GetFRDoc() == doc)
        {
            return p;
        }
    }
    return NULL;
}

FS_BOOL XbrlPdfTool::OnInit(FS_LPVOID) { return TRUE; }
FS_BOOL XbrlPdfTool::OnDestroy(FS_LPVOID) { return TRUE; }
void    XbrlPdfTool::OnActivate(FS_LPVOID, FS_BOOL) { s_Active = true; InvalidateAll(); }
void    XbrlPdfTool::OnDeactivate(FS_LPVOID) { s_Active = false; InvalidateAll(); }
FS_BOOL XbrlPdfTool::IsEnabled(FS_LPVOID) { return TRUE; }
FS_BOOL XbrlPdfTool::IsProcessing(FS_LPVOID) { return FALSE; }
FS_BOOL XbrlPdfTool::IsWndCapturing(FS_LPVOID) { return FALSE; }

FS_BOOL XbrlPdfTool::OnMouseMove(FS_LPVOID, FR_PageView, FS_UINT, FS_DevicePoint) { return FALSE; }
FS_BOOL XbrlPdfTool::OnLButtonUp(FS_LPVOID, FR_PageView, FS_UINT, FS_DevicePoint) { return FALSE; }

FS_BOOL XbrlPdfTool::OnLButtonDown(FS_LPVOID, FR_PageView pageView, FS_UINT, FS_DevicePoint point)
{
    if (pageView == NULL)
    {
        return FALSE;
    }
    FR_Document doc = FRPageViewGetDocument(pageView);
    CNavPage* nav = FindNavPageForDoc(doc);
    if (nav == NULL)
    {
        return FALSE;
    }

    const int pageIndex = FRPageViewGetPageIndex(pageView);
    FS_FloatPoint pagePt = { 0, 0 };
    FRPageViewDevicePointToPage(pageView, point.x, point.y, &pagePt);

    std::vector<int> hits;
    nav->HitTestPage(pageIndex, pagePt, hits);
    nav->OnPdfFactsClicked(hits);

    InvalidateAll();
    return TRUE;
}

FS_BOOL XbrlPdfTool::OnDraw(FS_LPVOID, FR_WinPort winPort, FS_DWORD)
{
    // MUST return TRUE always. Returning FALSE causes Foxit to call
    // FRToolOnDraw1 which is NULL in our callbacks -> null ptr crash.
    if (winPort == NULL || winPort->hDC == NULL)
    {
        return TRUE;
    }
    FR_Document doc = FRAppGetActiveDocOfPDDoc();
    CNavPage* nav = FindNavPageForDoc(doc);
    if (nav == NULL)
    {
        OutputDebugStringW(L"[XBRL] OnDraw: no NavPage for active doc\n");
        return TRUE;
    }
    FR_DocView docView = FRDocGetCurrentDocView(doc);
    if (docView == NULL)
    {
        OutputDebugStringW(L"[XBRL] OnDraw: no docView\n");
        return TRUE;
    }

    HDC hDC = winPort->hDC;
    HPEN redPen = ::CreatePen(PS_SOLID, 2, RGB(239, 68, 68));
    HPEN bluePen = ::CreatePen(PS_SOLID, 3, RGB(96, 165, 250));
    HGDIOBJ oldPen = ::SelectObject(hDC, redPen);
    HGDIOBJ oldBrush = ::SelectObject(hDC, ::GetStockObject(NULL_BRUSH));

    const int selectedFact = nav->GetSelectedClickedFactIndex();

    const int visibleCount = FRDocViewCountVisiblePageViews(docView);
    for (int v = 0; v < visibleCount; ++v)
    {
        FR_PageView pv = FRDocViewGetVisiblePageView(docView, v);
        if (pv == NULL)
        {
            continue;
        }
        const int pageIndex = FRPageViewGetPageIndex(pv);
        const std::vector<CNavPage::FactRect>& rects = nav->GetFactRectsForPage(pageIndex);
        if (rects.empty())
        {
            // Cache empty for this visible page. If we have not yet attempted to
            // build it (page parsed before the factset/model loaded, or before
            // the page handler was registered), ask the UI thread to build it.
            // Once built, an entry exists in the cache (possibly empty) so we
            // won't keep re-posting on every paint.
            if (!nav->IsPageRectsCached(pageIndex) && nav->GetSafeHwnd() != NULL)
            {
                ::PostMessage(nav->GetSafeHwnd(), WM_XBRL_BUILD_PAGE_RECTS,
                              static_cast<WPARAM>(pageIndex), 0);
            }
            continue;
        }
        {
            CString dbg;
            dbg.Format(L"[XBRL] OnDraw: drawing %zu rects on page %d\n", rects.size(), pageIndex);
            OutputDebugStringW(dbg);
        }

        // FRPageViewRectToDevice returns coordinates in the same DC space
        // that winPort->hDC already targets â€” draw directly with no offset
        // (the Foxit CustomTool sample draws this way).
        for (const CNavPage::FactRect& r : rects)
        {
            FS_Rect dev = { 0, 0, 0, 0 };
            FRPageViewRectToDevice(pv, &r.pageRect, &dev);

            const bool isSelected = (selectedFact >= 0) &&
                std::find(r.factIndices.begin(), r.factIndices.end(), selectedFact) != r.factIndices.end();
            ::SelectObject(hDC, isSelected ? bluePen : redPen);

            const int x1 = min(dev.left, dev.right);
            const int x2 = max(dev.left, dev.right);
            const int y1 = min(dev.top,  dev.bottom);
            const int y2 = max(dev.top,  dev.bottom);
            ::Rectangle(hDC, x1, y1, x2, y2);
        }
    }

    ::SelectObject(hDC, oldPen);
    ::SelectObject(hDC, oldBrush);
    ::DeleteObject(redPen);
    ::DeleteObject(bluePen);
    return TRUE;
}

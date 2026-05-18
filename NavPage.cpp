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
#include "NavPage.h"
#include "Resource.h"
#include "XbrlPdfTool.h"
#include <algorithm>
#include <set>

static std::vector<CNavPage*> g_NavPages;

//////////////////////////////////////////////////////////////////////////
BEGIN_MESSAGE_MAP(CMyTreeCtrl, CTreeCtrl)	
	ON_WM_SIZE()
	ON_WM_PAINT()
	ON_WM_LBUTTONDOWN()
	ON_WM_CREATE()
END_MESSAGE_MAP()

CMyTreeCtrl::CMyTreeCtrl(FR_Document pDoc)
{
	m_pDoc = pDoc;
   m_pFactset = NULL;
	m_mapItemsFacts.clear();
}

CMyTreeCtrl::~CMyTreeCtrl()
{
}

void CMyTreeCtrl::SetFactset(XbrlFactsetDocument* pFactset)
{
  m_pFactset = pFactset;
	RefreshFacts();
}

void CMyTreeCtrl::RefreshFacts(const std::set<int>* allowedFactIndices)
{
  DeleteAllItems();
	m_mapItemsFacts.clear();
	if (m_pFactset == NULL || !m_pFactset->IsLoaded())
	{
		return;
	}

	const std::vector<XbrlFactRecord>& facts = m_pFactset->Facts();
	for (size_t i = 0; i < facts.size(); ++i)
	{
		if (allowedFactIndices && allowedFactIndices->find(static_cast<int>(i)) == allowedFactIndices->end())
			continue;
	  CString itemText;
		itemText.Format(L"%S", facts[i].label.empty() ? facts[i].concept.c_str() : facts[i].label.c_str());
		HTREEITEM hItem = InsertItem(itemText);
		m_mapItemsFacts[hItem] = static_cast<int>(i);
	}
}

int CMyTreeCtrl::GetSelectedFactIndex() const
{
	HTREEITEM hItem = this->GetSelectedItem();
   std::map<HTREEITEM, int>::const_iterator it = m_mapItemsFacts.find(hItem);
	if (it == m_mapItemsFacts.end())
	{
      return -1;
	}
 return it->second;
}

static CString FormatLocatorSummary(const XbrlFactRecord& fact)
{
	if (fact.locators.empty())
	{
		return L"No PDF locators";
	}

	CString text;
	for (size_t i = 0; i < fact.locators.size(); ++i)
	{
		CString item;
		item.Format(L"p%d/mcid%d", fact.locators[i].page, fact.locators[i].mcid);
		if (!text.IsEmpty())
		{
			text += L", ";
		}
		text += item;
		if (i >= 5 && fact.locators.size() > 6)
		{
			CString more;
			more.Format(L", +%zu more", fact.locators.size() - i - 1);
			text += more;
			break;
		}
	}
	return text;
}

static std::string LocalNamePart(const std::string& qname)
{
	const size_t pos = qname.find(':');
	return pos == std::string::npos ? qname : qname.substr(pos + 1);
}

// Compose a multi-line fact description similar to the right-hand panel in
// model-pdf-viewer.html: shows the human label (when available) plus the
// QName, then all factDimensions key/value pairs (xbrl:entity, xbrl:period,
// xbrl:unit, xbrl:language first, then any taxonomy-defined dimensions),
// then the value and PDF locator summary. The value follows the html viewer:
// if the fact has any MCID locators with extracted text, the displayed value
// is the concatenation of that MCID text; otherwise the factset's stored
// value is used.
static CString FormatFactDetails(
	const XbrlFactRecord& fact,
	const CString& header,
	const std::map<int, std::map<int, std::wstring>>& mcidText)
{
	CString out;
	if (!header.IsEmpty()) out += header;

	out.AppendFormat(L"Fact: %S\r\n", fact.name.c_str());

	const std::string qname = fact.concept;
	const std::string local = LocalNamePart(qname);
	const bool labelDistinct = !fact.label.empty() && fact.label != local && fact.label != qname;
	if (labelDistinct)
	{
		out.AppendFormat(L"Concept: %S\r\n         %S\r\n", fact.label.c_str(), qname.c_str());
	}
	else
	{
		out.AppendFormat(L"Concept: %S\r\n", qname.c_str());
	}

	if (!fact.dimensions.empty())
	{
		// Build display order, skipping xbrl:concept (already shown as Concept above).
		static const char* kCoreOrder[] = {
			"xbrl:entity", "xbrl:period", "xbrl:unit", "xbrl:language" };
		std::vector<size_t> order;
		std::vector<bool> used(fact.dimensions.size(), false);
		for (size_t i = 0; i < fact.dimensions.size(); ++i)
		{
			if (fact.dimensions[i].first == "xbrl:concept")
				used[i] = true;
		}
		for (const char* core : kCoreOrder)
		{
			for (size_t i = 0; i < fact.dimensions.size(); ++i)
			{
				if (!used[i] && fact.dimensions[i].first == core)
				{
					order.push_back(i);
					used[i] = true;
				}
			}
		}
		for (size_t i = 0; i < fact.dimensions.size(); ++i)
		{
			if (!used[i]) order.push_back(i);
		}
		if (!order.empty())
		{
			out += L"Dimensions:\r\n";
			for (size_t idx : order)
			{
				const std::string& k = fact.dimensions[idx].first;
				const std::string& v = fact.dimensions[idx].second;
				out.AppendFormat(L"  %S: %S\r\n", LocalNamePart(k).c_str(), v.c_str());
			}
		}
	}
	else
	{
		if (!fact.entity.empty()) out.AppendFormat(L"Entity: %S\r\n", fact.entity.c_str());
		if (!fact.period.empty()) out.AppendFormat(L"Period: %S\r\n", fact.period.c_str());
		if (!fact.unit.empty())   out.AppendFormat(L"Unit: %S\r\n",   fact.unit.c_str());
	}

	// Compute display value: prefer MCID-text concatenation if any locator
	// MCIDs have extracted text on their page; otherwise fall back to the
	// factset's stored value (matches model-pdf-viewer.html behaviour).
	CString displayValue;
	bool fromMcid = false;
	for (const XbrlPdfLocator& loc : fact.locators)
	{
		const int pageIndex = loc.page - 1;
		auto pit = mcidText.find(pageIndex);
		if (pit == mcidText.end()) continue;
		auto mit = pit->second.find(loc.mcid);
		if (mit == pit->second.end()) continue;
		if (!mit->second.empty())
		{
			displayValue += CString(mit->second.c_str());
			fromMcid = true;
		}
	}
	if (!fromMcid && !fact.value.empty())
	{
		displayValue = CString(CA2T(fact.value.c_str(), CP_UTF8));
	}
	if (!displayValue.IsEmpty())
	{
		out.AppendFormat(L"Value: %s\r\n", displayValue.GetString());
	}
	out.AppendFormat(L"PDF: %s", FormatLocatorSummary(fact).GetString());
	return out;
}

void CMyTreeCtrl::OnSize(UINT nType, int cx, int cy)
{
	CTreeCtrl::OnSize(nType, cx, cy);
}

void CMyTreeCtrl::OnDestroy()
{
	CTreeCtrl::OnDestroy();
}

void CMyTreeCtrl::OnPaint()
{
	CTreeCtrl::OnPaint();
}

void CMyTreeCtrl::OnLButtonDown(UINT nFlags, CPoint point)
{
	CTreeCtrl::OnLButtonDown(nFlags, point);
	GetParent()->SendMessage(WM_COMMAND, MAKEWPARAM(IDC_MYTREECTRL, TVN_SELCHANGED), reinterpret_cast<LPARAM>(m_hWnd));
}

int  CMyTreeCtrl::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if(-1 == CTreeCtrl::OnCreate(lpCreateStruct))
		return -1;
	return 0;

}
//////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////
// CFilterPanel
//////////////////////////////////////////////////////////////////////////

BEGIN_MESSAGE_MAP(CFilterPanel, CWnd)
	ON_WM_PAINT()
	ON_WM_LBUTTONDOWN()
	ON_WM_SIZE()
	ON_WM_ERASEBKGND()
	ON_WM_VSCROLL()
	ON_WM_MOUSEWHEEL()
END_MESSAGE_MAP()

CFilterPanel::CFilterPanel() {}
CFilterPanel::~CFilterPanel() {}

void CFilterPanel::SetModel(const XbrlModelIndex* model,
							 const std::map<std::string, std::vector<int>>* conceptFacts)
{
	m_model = model;
	m_conceptFacts = conceptFacts;
	RebuildSections();
	m_scrollY = 0;
	if (GetSafeHwnd())
	{
		UpdateScrollBar();
		Invalidate();
	}
}

void CFilterPanel::ClearSelection()
{
	m_activeKind = FilterKind::None;
	m_activeName.clear();
	if (GetSafeHwnd())
		Invalidate();
}

int CFilterPanel::ContentHeight() const
{
	int h = 0;
	for (const auto& s : m_sections)
	{
		h += HeaderHeight();
		if (!s.collapsed)
			h += static_cast<int>(s.entries.size()) * RowHeight();
	}
	// Top padding (2) + small bottom padding so the last row isn't clipped
	// against the panel border or covered by the splitter.
	return h + 2 + 4;
}

void CFilterPanel::UpdateScrollBar()
{
	if (!GetSafeHwnd()) return;
	CRect cr; GetClientRect(&cr);
	const int content = ContentHeight();
	const int viewH = cr.Height();
	const int maxScroll = max(0, content - viewH);
	if (m_scrollY > maxScroll) m_scrollY = maxScroll;
	if (m_scrollY < 0) m_scrollY = 0;

	SCROLLINFO si = {};
	si.cbSize = sizeof(si);
	si.fMask = SIF_ALL;
	si.nMin = 0;
	si.nMax = max(0, content - 1);
	si.nPage = max(1, viewH);
	si.nPos = m_scrollY;
	SetScrollInfo(SB_VERT, &si, TRUE);
	ShowScrollBar(SB_VERT, content > viewH);
}

void CFilterPanel::ScrollTo(int newY)
{
	CRect cr; GetClientRect(&cr);
	const int maxScroll = max(0, ContentHeight() - cr.Height());
	newY = max(0, min(newY, maxScroll));
	if (newY == m_scrollY) return;
	m_scrollY = newY;
	SCROLLINFO si = {}; si.cbSize = sizeof(si); si.fMask = SIF_POS; si.nPos = m_scrollY;
	SetScrollInfo(SB_VERT, &si, TRUE);
	Invalidate();
}

void CFilterPanel::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* /*pSB*/)
{
	SCROLLINFO si = {}; si.cbSize = sizeof(si); si.fMask = SIF_ALL;
	GetScrollInfo(SB_VERT, &si);
	int y = si.nPos;
	switch (nSBCode)
	{
	case SB_LINEUP:        y -= RowHeight(); break;
	case SB_LINEDOWN:      y += RowHeight(); break;
	case SB_PAGEUP:        y -= si.nPage; break;
	case SB_PAGEDOWN:      y += si.nPage; break;
	case SB_THUMBTRACK:
	case SB_THUMBPOSITION: y = si.nTrackPos; break;
	case SB_TOP:           y = 0; break;
	case SB_BOTTOM:        y = si.nMax; break;
	default: break;
	}
	ScrollTo(y);
}

BOOL CFilterPanel::OnMouseWheel(UINT /*nFlags*/, short zDelta, CPoint /*pt*/)
{
	ScrollTo(m_scrollY - (zDelta / WHEEL_DELTA) * RowHeight() * 3);
	return TRUE;
}

void CFilterPanel::RebuildSections()
{
	m_sections.clear();
	if (!m_model) return;

	// Cubes section
	if (!m_model->cubes.empty())
	{
		Section cubeSection;
		cubeSection.title = "Cubes";
		cubeSection.collapsed = false;
		for (const auto& name : m_model->cubes)
		{
			FilterEntry e;
			e.kind = FilterKind::Cube;
			e.name = name;
			e.label = m_model->CubeLabel(name);
			e.factCount = m_conceptFacts ? m_model->CubeFactCount(name, *m_conceptFacts) : 0;
			cubeSection.entries.push_back(e);
		}
		m_sections.push_back(cubeSection);
	}

	// Networks section
	if (!m_model->networks.empty())
	{
		Section netSection;
		netSection.title = "Networks";
		netSection.collapsed = false;
		for (const auto& name : m_model->networks)
		{
			FilterEntry e;
			e.kind = FilterKind::Network;
			e.name = name;
			e.label = m_model->NetworkLabel(name);
			e.factCount = m_conceptFacts ? m_model->NetworkFactCount(name, *m_conceptFacts) : 0;
			netSection.entries.push_back(e);
		}
		m_sections.push_back(netSection);
	}
}

void CFilterPanel::HitTest(CPoint pt, int& outSection, int& outItem) const
{
	outSection = -1;
	outItem = -1;
	int y = 2 - m_scrollY;
	for (int s = 0; s < static_cast<int>(m_sections.size()); ++s)
	{
		if (pt.y >= y && pt.y < y + HeaderHeight())
		{
			outSection = s;
			outItem = -1; // header hit
			return;
		}
		y += HeaderHeight();
		if (!m_sections[s].collapsed)
		{
			for (int i = 0; i < static_cast<int>(m_sections[s].entries.size()); ++i)
			{
				if (pt.y >= y && pt.y < y + RowHeight())
				{
					outSection = s;
					outItem = i;
					return;
				}
				y += RowHeight();
			}
		}
	}
}

void CFilterPanel::EnsureFonts()
{
	if ((HFONT)m_itemFont != NULL) return;
	NONCLIENTMETRICS ncm = {};
	ncm.cbSize = sizeof(ncm);
	SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	LOGFONT lf = ncm.lfMessageFont;
	m_itemFont.CreateFontIndirect(&lf);
	LOGFONT lfh = lf; lfh.lfWeight = FW_BOLD;
	m_headerFont.CreateFontIndirect(&lfh);
	LOGFONT lfb = lf;
	if (lfb.lfHeight < 0) lfb.lfHeight += 1; else if (lfb.lfHeight > 0) lfb.lfHeight = max(8, lfb.lfHeight - 1);
	m_badgeFont.CreateFontIndirect(&lfb);
}

void CFilterPanel::OnPaint()
{
	CPaintDC realDc(this);
	CRect client;
	GetClientRect(&client);

	// Nothing to paint yet (e.g. WM_PAINT fires before first layout).
	if (client.Width() <= 0 || client.Height() <= 0)
		return;

	// Double-buffer to eliminate flicker.
	CDC memDc;
	if (!memDc.CreateCompatibleDC(&realDc))
		return;
	CBitmap memBmp;
	if (!memBmp.CreateCompatibleBitmap(&realDc, client.Width(), client.Height()))
		return;
	CBitmap* pOldBmp = memDc.SelectObject(&memBmp);
	CDC& dc = memDc;

	EnsureFonts();

	// Background (light theme to match the rest of the panel)
	dc.FillSolidRect(&client, RGB(255, 255, 255));

	// Colours
	const COLORREF clrHeaderBg     = RGB(240, 242, 246);
	const COLORREF clrHeaderText   = RGB(60, 70, 90);
	const COLORREF clrHeaderBorder = RGB(210, 215, 222);
	const COLORREF clrItemBg       = RGB(255, 255, 255);
	const COLORREF clrItemText     = RGB(20, 24, 32);
	const COLORREF clrActiveBg     = RGB(220, 232, 252);
	const COLORREF clrActiveBar    = RGB(46, 117, 217);
	const COLORREF clrBadgeBg      = RGB(245, 247, 250);
	const COLORREF clrBadgeText    = RGB(80, 90, 110);
	const COLORREF clrBadgeBorder  = RGB(200, 206, 215);

	CFont* pOldFont = dc.SelectObject(&m_itemFont);

	int y = 2 - m_scrollY;
	for (int s = 0; s < static_cast<int>(m_sections.size()); ++s)
	{
		const Section& sec = m_sections[s];

		// --- Section header ---
		CRect hdrRect(0, y, client.right, y + HeaderHeight());
		dc.FillSolidRect(&hdrRect, clrHeaderBg);
		CPen borderPen(PS_SOLID, 1, clrHeaderBorder);
		CPen* pOldPen = dc.SelectObject(&borderPen);
		dc.MoveTo(0, y + HeaderHeight() - 1);
		dc.LineTo(client.right, y + HeaderHeight() - 1);
		dc.SelectObject(pOldPen);

		// Chevron
		const int chX = 8, chY = y + HeaderHeight() / 2;
		CPen chevPen(PS_SOLID, 1, clrHeaderText);
		pOldPen = dc.SelectObject(&chevPen);
		if (sec.collapsed)
		{
			// right-pointing triangle
			dc.MoveTo(chX - 3, chY - 4); dc.LineTo(chX + 3, chY); dc.LineTo(chX - 3, chY + 4); dc.LineTo(chX - 3, chY - 4);
		}
		else
		{
			// down-pointing triangle
			dc.MoveTo(chX - 4, chY - 2); dc.LineTo(chX, chY + 3); dc.LineTo(chX + 4, chY - 2); dc.LineTo(chX - 4, chY - 2);
		}
		dc.SelectObject(pOldPen);

		dc.SelectObject(&m_headerFont);
		dc.SetTextColor(clrHeaderText);
		dc.SetBkMode(TRANSPARENT);
		CRect textRect(24, y, client.right - 4, y + HeaderHeight());
		CString hdrTitle = CString(sec.title.c_str());
		hdrTitle.MakeUpper();
		dc.DrawText(hdrTitle, &textRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

		y += HeaderHeight();

		if (sec.collapsed)
			continue;

		// --- Items ---
		for (int i = 0; i < static_cast<int>(sec.entries.size()); ++i)
		{
			const FilterEntry& entry = sec.entries[i];
			CRect rowRect(0, y, client.right, y + RowHeight());

			const bool isActive = (entry.kind == m_activeKind && entry.name == m_activeName);
			dc.FillSolidRect(&rowRect, isActive ? clrActiveBg : clrItemBg);

			// Active left border bar
			if (isActive)
			{
				CRect barRect(0, y, 2, y + RowHeight());
				dc.FillSolidRect(&barRect, clrActiveBar);
			}

			// Label
			dc.SelectObject(&m_itemFont);
			dc.SetTextColor(clrItemText);
			CRect labelRect(10, y, client.right - 36, y + RowHeight());
			dc.DrawText(CString(entry.label.c_str()), &labelRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

			// Fact-count badge
			if (entry.factCount > 0)
			{
				CString badge;
				badge.Format(L"%d", entry.factCount);
				dc.SelectObject(&m_badgeFont);
				CSize textSz = dc.GetTextExtent(badge);
				const int badgeW = max(18, textSz.cx + 10);
				const int badgeH = 14;
				const int badgeX = client.right - badgeW - 4;
				const int badgeY = y + (RowHeight() - badgeH) / 2;
				CRect badgeRect(badgeX, badgeY, badgeX + badgeW, badgeY + badgeH);
				CBrush bgBrush(clrBadgeBg);
				CPen bdPen(PS_SOLID, 1, clrBadgeBorder);
				pOldPen = dc.SelectObject(&bdPen);
				CBrush* pOldBrush = dc.SelectObject(&bgBrush);
				dc.RoundRect(&badgeRect, CPoint(8, 8));
				dc.SelectObject(pOldPen);
				dc.SelectObject(pOldBrush);
				dc.SetTextColor(clrBadgeText);
				dc.DrawText(badge, &badgeRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
			}

			y += RowHeight();
		}
	}

	dc.SelectObject(pOldFont);
	realDc.BitBlt(0, 0, client.Width(), client.Height(), &memDc, 0, 0, SRCCOPY);
	if (pOldBmp) memDc.SelectObject(pOldBmp);
}

void CFilterPanel::OnLButtonDown(UINT nFlags, CPoint point)
{
	int sec, item;
	HitTest(point, sec, item);
	if (sec < 0) return;

	if (item < 0)
	{
		// Toggle section collapse
		m_sections[sec].collapsed = !m_sections[sec].collapsed;
		UpdateScrollBar();
		Invalidate();
		// Notify parent so it can resize
		if (GetParent())
			GetParent()->SendMessage(WM_COMMAND, MAKEWPARAM(IDC_FILTER_PANEL, BN_CLICKED), reinterpret_cast<LPARAM>(m_hWnd));
		return;
	}

	const FilterEntry& entry = m_sections[sec].entries[item];
	const bool wasActive = (entry.kind == m_activeKind && entry.name == m_activeName);
	if (wasActive)
	{
		m_activeKind = FilterKind::None;
		m_activeName.clear();
	}
	else
	{
		m_activeKind = entry.kind;
		m_activeName = entry.name;
	}
	Invalidate();
	if (GetParent())
		GetParent()->SendMessage(WM_COMMAND, MAKEWPARAM(IDC_FILTER_PANEL, BN_CLICKED), reinterpret_cast<LPARAM>(m_hWnd));
}

void CFilterPanel::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	UpdateScrollBar();
	Invalidate();
}

BOOL CFilterPanel::OnEraseBkgnd(CDC* pDC)
{
	UNREFERENCED_PARAMETER(pDC);
	return TRUE;
}

//////////////////////////////////////////////////////////////////////////
// CFilterSplitter — drag-handle that resizes the filter panel.
//////////////////////////////////////////////////////////////////////////
BEGIN_MESSAGE_MAP(CFilterSplitter, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_MOUSEMOVE()
	ON_WM_SETCURSOR()
END_MESSAGE_MAP()

void CFilterSplitter::OnPaint()
{
	CPaintDC dc(this);
	CRect rc; GetClientRect(&rc);
	if (rc.Width() <= 0 || rc.Height() <= 0)
		return;
	dc.FillSolidRect(&rc, RGB(225, 228, 233));
	// Draw a 24px wide grip in the centre.
	const int cx = rc.Width() / 2;
	const int cy = rc.Height() / 2;
	const COLORREF clrDot = RGB(150, 156, 165);
	for (int i = -2; i <= 2; ++i)
		dc.FillSolidRect(cx + i * 4 - 1, cy - 1, 2, 2, clrDot);
}

BOOL CFilterSplitter::OnEraseBkgnd(CDC*) { return TRUE; }

BOOL CFilterSplitter::OnSetCursor(CWnd*, UINT, UINT)
{
	::SetCursor(::LoadCursor(NULL, IDC_SIZENS));
	return TRUE;
}

void CFilterSplitter::OnLButtonDown(UINT, CPoint point)
{
	CNavPage* nav = dynamic_cast<CNavPage*>(GetParent());
	if (!nav) return;
	m_dragging = true;
	CPoint screenPt = point; ClientToScreen(&screenPt);
	m_dragStartY = screenPt.y;
	m_dragStartHeight = (m_kind == Kind::Details)
		? nav->GetDetailsPanelHeight()
		: nav->GetFilterPanelHeight();
	SetCapture();
}

void CFilterSplitter::OnLButtonUp(UINT, CPoint)
{
	if (m_dragging)
	{
		m_dragging = false;
		ReleaseCapture();
	}
}

void CFilterSplitter::OnMouseMove(UINT, CPoint point)
{
	if (!m_dragging) return;
	CNavPage* nav = dynamic_cast<CNavPage*>(GetParent());
	if (!nav) return;
	CPoint screenPt = point; ClientToScreen(&screenPt);
	const int delta = screenPt.y - m_dragStartY;
	if (m_kind == Kind::Details)
		nav->SetDetailsPanelHeight(m_dragStartHeight - delta);
	else
		nav->SetFilterPanelHeight(m_dragStartHeight + delta);
}

//////////////////////////////////////////////////////////////////////////
BEGIN_MESSAGE_MAP(CNavPage, CWnd)
	ON_WM_SIZE()
	ON_WM_PAINT()
	ON_WM_CREATE()
	ON_WM_ERASEBKGND()
  ON_BN_CLICKED(IDC_MYBTN_LOADFACTSET, &CNavPage::LoadFactset)
	ON_BN_CLICKED(IDC_MYBTN_LOADMODEL, &CNavPage::LoadModel)
	ON_BN_CLICKED(IDC_MYBTN_SAVEFACTSET, &CNavPage::SaveFactset)
	ON_BN_CLICKED(IDC_MYBTN_UPDATEFACT, &CNavPage::UpdateFactValue)
	ON_BN_CLICKED(IDC_MYBTN_SHOWONPDF, &CNavPage::ShowSelectedFactOnPdf)
	ON_BN_CLICKED(IDC_MYBTN_PDFSELECT, &CNavPage::TogglePdfSelectTool)
	ON_BN_CLICKED(IDC_MYBTN_FACTPREV, &CNavPage::OnFactPrev)
	ON_BN_CLICKED(IDC_MYBTN_FACTNEXT, &CNavPage::OnFactNext)
	ON_BN_CLICKED(IDC_MYBTN_CLEARFILTER, &CNavPage::OnClearFilter)
	ON_BN_CLICKED(IDC_FILTER_PANEL, &CNavPage::OnFilterChanged)
   ON_NOTIFY(TVN_SELCHANGED, IDC_MYTREECTRL, &CNavPage::OnTreeSelectionChanged)
   ON_MESSAGE(WM_XBRL_BUILD_PAGE_RECTS, &CNavPage::OnBuildPageRects)
END_MESSAGE_MAP()

CNavPage::CNavPage(FR_Document pDoc)
{
 m_pLoadFactsetBtn = new CButton();
	m_pLoadModelBtn = new CButton();
	m_pSaveFactsetBtn = new CButton();
	m_pUpdateFactBtn = new CButton();
	m_pShowOnPdfBtn = new CButton();
	m_pPdfSelectBtn = new CButton();
	m_pFactPrevBtn = new CButton();
	m_pFactNextBtn = new CButton();
	m_pClearFilterBtn = new CButton();
	m_pFactValueEdit = new CEdit();
	m_pFactDetails = new CEdit();
	m_pFilterLabel = new CStatic();
	m_pFactsLabel = new CStatic();
	m_pTreeCtrl = new CMyTreeCtrl(pDoc);
	m_pFilterPanel = new CFilterPanel();
	m_pFilterSplitter = new CFilterSplitter();
	m_pDetailsSplitter = new CFilterSplitter();
	m_pDetailsSplitter->SetKind(CFilterSplitter::Kind::Details);
	m_userFilterHeight = -1;
	m_userDetailsHeight = -1;
	m_clickedSelected = -1;
	g_NavPages.push_back(this);
}

CNavPage::~CNavPage()
{
  delete m_pLoadFactsetBtn;
	delete m_pLoadModelBtn;
	delete m_pSaveFactsetBtn;
	delete m_pUpdateFactBtn;
	delete m_pShowOnPdfBtn;
	delete m_pPdfSelectBtn;
	delete m_pFactPrevBtn;
	delete m_pFactNextBtn;
	delete m_pClearFilterBtn;
	delete m_pFactValueEdit;
	delete m_pFactDetails;
	delete m_pFilterLabel;
	delete m_pFactsLabel;
	delete m_pTreeCtrl;
	delete m_pFilterPanel;
	delete m_pFilterSplitter;
	delete m_pDetailsSplitter;
	g_NavPages.erase(std::remove(g_NavPages.begin(), g_NavPages.end(), this), g_NavPages.end());
}

void CNavPage::OnSize(UINT nType, int cx, int cy)
{
	CString dbg;
	dbg.Format(L"[XBRL] CNavPage::OnSize cx=%d cy=%d\n", cx, cy);
	OutputDebugStringW(dbg);
	const int margin = 6;
	const int btnH   = 28;
	const int btnW   = max(70, (cx - margin * 4) / 3);

	// Row 1: Load factset / Load model / Save as
	int y = margin;
	m_pLoadFactsetBtn->MoveWindow(margin, y, btnW, btnH);
	m_pLoadModelBtn->MoveWindow(margin * 2 + btnW, y, btnW, btnH);
	m_pSaveFactsetBtn->MoveWindow(margin * 3 + btnW * 2, y, btnW, btnH);
	y += btnH + margin;

	// Filter panel (accordion) — capped so it can't push the bottom controls off-screen.
	// Reserve room for tree (>=120) + details (96) + value edit + 3 button rows + margins.
	const int reservedBelow = 120 + 110 + btnH * 3 + margin * 6;
	const int splitterH = 6;
	const int factsLabelH = 26;

	const int upperAvail = max(0, cy - y - reservedBelow); // total room shared by filter+splitter+(label+tree)
	const int filterContent = (m_pFilterPanel && m_pFilterPanel->GetSafeHwnd())
		? max(0, m_pFilterPanel->ContentHeight())
		: 0;

	// Default: balance filter and tree areas, but never let the filter
	// take more than its content needs.
	const int treeMin = 80;
	const int filterMin = 24;
	int filterH = (m_userFilterHeight >= 0)
		? m_userFilterHeight
		: min(filterContent, max(filterMin, upperAvail / 2));

	// Clamp so the tree always has at least treeMin pixels and so the filter
	// doesn't exceed its content (no point showing empty rows).
	const int maxFilterH = max(filterMin, upperAvail - splitterH - factsLabelH - treeMin);
	filterH = max(filterMin, min(filterH, maxFilterH));
	if (filterContent > 0)
		filterH = min(filterH, max(filterMin, filterContent));

	if (m_pFilterPanel && m_pFilterPanel->GetSafeHwnd())
	{
		m_pFilterPanel->MoveWindow(0, y, cx, filterH);
		if (cx > 0 && filterH > 0 && !(m_pFilterPanel->GetStyle() & WS_VISIBLE))
			m_pFilterPanel->ShowWindow(SW_SHOWNA);
	}
	y += filterH;

	// Splitter handle (always present so the user can resize the filter area).
	if (m_pFilterSplitter && m_pFilterSplitter->GetSafeHwnd())
	{
		m_pFilterSplitter->MoveWindow(0, y, cx, splitterH);
		if (cx > 0 && splitterH > 0 && !(m_pFilterSplitter->GetStyle() & WS_VISIBLE))
			m_pFilterSplitter->ShowWindow(SW_SHOWNA);
	}
	y += splitterH;

	// Active-filter label + clear button (only if filter is active)
	const bool hasFilter = m_pFilterPanel &&
		m_pFilterPanel->GetActiveKind() != CFilterPanel::FilterKind::None;
	if (m_pFilterLabel && m_pFilterLabel->GetSafeHwnd())
	{
		m_pFilterLabel->ShowWindow(hasFilter ? SW_SHOW : SW_HIDE);
		m_pClearFilterBtn->ShowWindow(hasFilter ? SW_SHOW : SW_HIDE);
		if (hasFilter)
		{
			const int clearW = 48;
			m_pFilterLabel->MoveWindow(margin, y + 2, cx - margin * 2 - clearW - 4, btnH);
			m_pClearFilterBtn->MoveWindow(cx - margin - clearW, y, clearW, btnH);
			y += btnH + margin;
		}
	}

	// "Facts" header bar (always visible above the tree).
	if (m_pFactsLabel && m_pFactsLabel->GetSafeHwnd())
		m_pFactsLabel->MoveWindow(margin, y, cx - margin * 2, factsLabelH);
	y += factsLabelH;

	// Bottom area (details + edit + 2 button rows). Compute desired details
	// height (user override or default) and reserve space for the rest.
	const int bottomFixed = btnH /*value edit*/ + btnH /*update/show*/ + btnH /*pdf/prev/next*/ + margin * 4 + splitterH;
	const int defaultDetailsH = 220;
	int detailsH = (m_userDetailsHeight >= 0) ? m_userDetailsHeight : defaultDetailsH;
	// Clamp so the tree keeps at least 60 px and details at least 40 px.
	const int treeMinBottom = 60;
	const int upperRemainingForTree = cy - y - bottomFixed - detailsH;
	if (upperRemainingForTree < treeMinBottom)
		detailsH = max(40, cy - y - bottomFixed - treeMinBottom);

	// Fact tree — takes remaining upper half
	const int treeH = max(treeMinBottom, cy - y - bottomFixed - detailsH);
	m_pTreeCtrl->MoveWindow(margin, y, cx - margin * 2, treeH);
	y += treeH + margin;

	// Splitter between fact tree and details.
	if (m_pDetailsSplitter && m_pDetailsSplitter->GetSafeHwnd())
	{
		m_pDetailsSplitter->MoveWindow(0, y, cx, splitterH);
		if (cx > 0 && splitterH > 0 && !(m_pDetailsSplitter->GetStyle() & WS_VISIBLE))
			m_pDetailsSplitter->ShowWindow(SW_SHOWNA);
	}
	y += splitterH;

	// Fact detail static (multiline read-only area)
	m_pFactDetails->MoveWindow(margin, y, cx - margin * 2, detailsH);
	y += detailsH + margin;

	// Value edit
	m_pFactValueEdit->MoveWindow(margin, y, cx - margin * 2, btnH);
	y += btnH + margin;

	// Update / Show on PDF
	const int halfW = (cx - margin * 3) / 2;
	m_pUpdateFactBtn->MoveWindow(margin, y, halfW, btnH);
	m_pShowOnPdfBtn->MoveWindow(margin * 2 + halfW, y, halfW, btnH);
	y += btnH + margin;

	// PDF select / Prev / Next
	const int thirdW = max(55, (cx - margin * 4) / 3);
	m_pPdfSelectBtn->MoveWindow(margin, y, thirdW, btnH);
	m_pFactPrevBtn->MoveWindow(margin * 2 + thirdW, y, thirdW, btnH);
	m_pFactNextBtn->MoveWindow(margin * 3 + thirdW * 2, y, thirdW, btnH);

	CWnd::OnSize(nType, cx, cy);
}

void CNavPage::OnDestroy()
{
	m_pLoadFactsetBtn->DestroyWindow();
	m_pLoadModelBtn->DestroyWindow();
	m_pSaveFactsetBtn->DestroyWindow();
	m_pUpdateFactBtn->DestroyWindow();
	m_pShowOnPdfBtn->DestroyWindow();
	m_pPdfSelectBtn->DestroyWindow();
	m_pFactPrevBtn->DestroyWindow();
	m_pFactNextBtn->DestroyWindow();
	if (m_pClearFilterBtn->GetSafeHwnd()) m_pClearFilterBtn->DestroyWindow();
	m_pFactValueEdit->DestroyWindow();
	m_pFactDetails->DestroyWindow();
	if (m_pFilterLabel->GetSafeHwnd()) m_pFilterLabel->DestroyWindow();
	if (m_pFactsLabel->GetSafeHwnd()) m_pFactsLabel->DestroyWindow();
	m_pTreeCtrl->DestroyWindow();
	if (m_pFilterPanel->GetSafeHwnd()) m_pFilterPanel->DestroyWindow();
	if (m_pFilterSplitter && m_pFilterSplitter->GetSafeHwnd()) m_pFilterSplitter->DestroyWindow();
	if (m_pDetailsSplitter && m_pDetailsSplitter->GetSafeHwnd()) m_pDetailsSplitter->DestroyWindow();
	CWnd::OnDestroy();
}

void CNavPage::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	this->GetClientRect(&rc);
	dc.FillSolidRect(&rc, RGB(255,255,255));
}

BOOL CNavPage::OnEraseBkgnd(CDC* /*pDC*/)
{
	// Children paint their own backgrounds; suppress default erase to reduce flicker.
	return TRUE;
}

int  CNavPage::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if(-1 == CWnd::OnCreate(lpCreateStruct))
		return -1;

   m_pLoadFactsetBtn->Create(_T("Load facts"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_LOADFACTSET);

   m_pLoadModelBtn->Create(_T("Load model"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_LOADMODEL);

   m_pSaveFactsetBtn->Create(_T("Save as"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_SAVEFACTSET);

	m_pTreeCtrl->Create(WS_VISIBLE | WS_TABSTOP | WS_CHILD | WS_BORDER
		| TVS_HASBUTTONS | TVS_LINESATROOT | TVS_HASLINES
		| TVS_DISABLEDRAGDROP,
		CRect(0, 0, 0, 0), this, IDC_MYTREECTRL);
   m_pTreeCtrl->SetFactset(&m_factset);

	m_pFactDetails->Create(WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL
		| ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | ES_LEFT,
		CRect(0, 0, 0, 0), this, IDC_FACT_DETAILS);
	m_pFactDetails->SetWindowText(_T("Load a factset PDF JSON and an XBRL model JSON to begin editing."));
	m_pFactValueEdit->Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
		CRect(0, 0, 0, 0), this, IDC_FACT_VALUE_EDIT);
	m_pUpdateFactBtn->Create(_T("Update selected fact value"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_UPDATEFACT);
	m_pShowOnPdfBtn->Create(_T("Show on PDF"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_SHOWONPDF);
	m_pPdfSelectBtn->Create(_T("PDF Select"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_PDFSELECT);
	m_pFactPrevBtn->Create(_T("<- Prev fact"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_DISABLED,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_FACTPREV);
	m_pFactNextBtn->Create(_T("Next fact ->"), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_DISABLED,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_FACTNEXT);

	// Filter panel (cubes / networks accordion). Created hidden — OnSize
	// shows it once it has a non-zero rectangle to paint into.
	m_pFilterPanel->CreateEx(0, AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW),
		_T(""), WS_CHILD | WS_VSCROLL,
		CRect(0, 0, 0, 0), this, IDC_FILTER_PANEL);

	// Splitter handle just below the filter panel. Also created hidden
	// until OnSize gives it a real rect.
	m_pFilterSplitter->CreateEx(0,
		AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, IDC_SIZENS)),
		_T(""), WS_CHILD,
		CRect(0, 0, 0, 0), this, IDC_FILTER_SPLITTER);

	// Splitter handle between the fact tree and the fact-details pane.
	m_pDetailsSplitter->CreateEx(0,
		AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, IDC_SIZENS)),
		_T(""), WS_CHILD,
		CRect(0, 0, 0, 0), this, IDC_DETAILS_SPLITTER);

	// Active-filter label and clear button (initially hidden until a filter is set)
	m_pFilterLabel->Create(_T(""), WS_CHILD | SS_LEFT,
		CRect(0, 0, 0, 0), this, IDC_FILTER_LABEL);
	m_pClearFilterBtn->Create(_T("Clear"), WS_CHILD | BS_PUSHBUTTON,
		CRect(0, 0, 0, 0), this, IDC_MYBTN_CLEARFILTER);

	// Header label that sits above the fact tree (always visible).
	m_pFactsLabel->Create(_T("Facts"), WS_CHILD | WS_VISIBLE | SS_LEFT,
		CRect(0, 0, 0, 0), this, 0xFFFE);

	// Apply a single shared GUI font (Segoe UI / system message font) to all
	// child controls so the cube/network panel matches the rest of the UI.
	NONCLIENTMETRICS ncm = {};
	ncm.cbSize = sizeof(ncm);
	SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	static CFont s_uiFont;
	if ((HFONT)s_uiFont == NULL)
		s_uiFont.CreateFontIndirect(&ncm.lfMessageFont);
	HFONT hFont = (HFONT)s_uiFont;
	CWnd* statics[] = { m_pFactDetails, m_pFilterLabel, m_pFactsLabel,
		m_pLoadFactsetBtn, m_pLoadModelBtn, m_pSaveFactsetBtn,
		m_pUpdateFactBtn, m_pShowOnPdfBtn, m_pPdfSelectBtn,
		m_pFactPrevBtn, m_pFactNextBtn, m_pClearFilterBtn,
		m_pFactValueEdit, m_pTreeCtrl };
	for (CWnd* w : statics)
		if (w && w->GetSafeHwnd()) w->SendMessage(WM_SETFONT, (WPARAM)hFont, TRUE);

	return 0;
}

void CNavPage::LoadFactset()
{
	OutputDebugStringW(L"[XBRL] LoadFactset: entry\n");
	CFileDialog dlg(TRUE, L"json", NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, L"XBRL factset JSON (*.json)|*.json|All files (*.*)|*.*||", this);
	if (dlg.DoModal() != IDOK)
	{
		return;
	}

	CString error;
	if (!m_factset.LoadFromFile(dlg.GetPathName(), error))
	{
		OutputDebugStringW(L"[XBRL] LoadFactset: LoadFromFile FAILED\n");
		AfxMessageBox(error);
		return;
	}
	CString dbg;
	dbg.Format(L"[XBRL] LoadFactset: loaded %zu facts\n", m_factset.Facts().size());
	OutputDebugStringW(dbg);
	OutputDebugStringW(L"[XBRL] LoadFactset: ApplyModelLabels...\n");
	m_factset.ApplyModelLabels(m_modelIndex);
	OutputDebugStringW(L"[XBRL] LoadFactset: BuildConceptFactMap...\n");
	m_conceptFactMap = BuildConceptFactMap();
	OutputDebugStringW(L"[XBRL] LoadFactset: SetModel on filter panel...\n");
	if (m_pFilterPanel) m_pFilterPanel->SetModel(&m_modelIndex, &m_conceptFactMap);
	OutputDebugStringW(L"[XBRL] LoadFactset: ApplyFilter...\n");
	ApplyFilter();
	OutputDebugStringW(L"[XBRL] LoadFactset: RebuildPageFactCache...\n");
	RebuildPageFactCache();
	OutputDebugStringW(L"[XBRL] LoadFactset: cache rebuilt\n");
	// Auto-activate our tool so Foxit calls XbrlPdfTool::OnDraw — that is the
	// only path that paints the fact rectangles. Without this, the user has
	// to click "PDF Select" before any rectangles appear.
	if (!XbrlPdfTool::IsActive())
	{
		OutputDebugStringW(L"[XBRL] LoadFactset: activating XbrlPdfTool\n");
		XbrlPdfTool::Activate();
		if (m_pPdfSelectBtn->GetSafeHwnd() != NULL)
		{
			m_pPdfSelectBtn->SetWindowText(_T("PDF Select (on)"));
		}
	}
	else
	{
		OutputDebugStringW(L"[XBRL] LoadFactset: XbrlPdfTool already active\n");
	}
	XbrlPdfTool::InvalidateAll();
	CString status;
	status.Format(L"Loaded %zu facts from %s", m_factset.Facts().size(), dlg.GetFileName().GetString());
	ShowStatus(status);
}

void CNavPage::LoadModel()
{
  CFileDialog dlg(TRUE, L"json", NULL, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY, L"XBRL model JSON (*.json)|*.json|All files (*.*)|*.*||", this);
	if (dlg.DoModal() != IDOK)
	{
		return;
	}

	CString error;
	if (!XbrlFactsetDocument::LoadModelIndexFromFile(dlg.GetPathName(), m_modelIndex, error))
	{
		AfxMessageBox(error);
		return;
	}
	m_modelPath = dlg.GetPathName();
	m_factset.ApplyModelLabels(m_modelIndex);
	m_conceptFactMap = BuildConceptFactMap();
	m_pFilterPanel->SetModel(&m_modelIndex, &m_conceptFactMap);
	ApplyFilter();
	RebuildPageFactCache();
	XbrlPdfTool::InvalidateAll();
	CString status;
	status.Format(L"Loaded model labels: %zu, cubes: %zu, networks: %zu", m_modelIndex.labels.size(), m_modelIndex.cubes.size(), m_modelIndex.networks.size());
	ShowStatus(status);
}

std::map<std::string, std::vector<int>> CNavPage::BuildConceptFactMap() const
{
	std::map<std::string, std::vector<int>> result;
	const std::vector<XbrlFactRecord>& facts = m_factset.Facts();
	for (size_t i = 0; i < facts.size(); ++i)
	{
		if (!facts[i].concept.empty())
			result[facts[i].concept].push_back(static_cast<int>(i));
	}
	return result;
}

void CNavPage::ApplyFilter()
{
	OutputDebugStringW(L"[XBRL] ApplyFilter: enter\n");
	const CFilterPanel::FilterKind kind = m_pFilterPanel ? m_pFilterPanel->GetActiveKind() : CFilterPanel::FilterKind::None;
	CString factsHeader;
	if (kind == CFilterPanel::FilterKind::None)
	{
		m_pTreeCtrl->RefreshFacts(nullptr);
		if (m_pFilterLabel && m_pFilterLabel->GetSafeHwnd())
			m_pFilterLabel->SetWindowText(_T(""));
		factsHeader.Format(L"Facts (%zu)", m_factset.Facts().size());
	}
	else
	{
		const std::string& name = m_pFilterPanel->GetActiveName();
		const std::set<std::string>* concepts = nullptr;
		CString prefix;
		std::string label;
		if (kind == CFilterPanel::FilterKind::Cube)
		{
			auto it = m_modelIndex.cubeConcepts.find(name);
			if (it != m_modelIndex.cubeConcepts.end()) concepts = &it->second;
			prefix = L"Cube: ";
			label = m_modelIndex.CubeLabel(name);
		}
		else
		{
			auto it = m_modelIndex.networkConcepts.find(name);
			if (it != m_modelIndex.networkConcepts.end()) concepts = &it->second;
			prefix = L"Network: ";
			label = m_modelIndex.NetworkLabel(name);
		}

		std::set<int> allowed;
		if (concepts)
		{
			for (const auto& c : *concepts)
			{
				auto fit = m_conceptFactMap.find(c);
				if (fit != m_conceptFactMap.end())
					for (int idx : fit->second) allowed.insert(idx);
			}
		}
		m_pTreeCtrl->RefreshFacts(&allowed);

		CString status;
		status.Format(L"%s%S  (%d facts)", prefix.GetString(), label.c_str(), static_cast<int>(allowed.size()));
		if (m_pFilterLabel && m_pFilterLabel->GetSafeHwnd())
			m_pFilterLabel->SetWindowText(status);
		factsHeader.Format(L"Facts (%d of %zu)", static_cast<int>(allowed.size()), m_factset.Facts().size());
	}

	if (m_pFactsLabel && m_pFactsLabel->GetSafeHwnd())
		m_pFactsLabel->SetWindowText(factsHeader);

	// Trigger a relayout so filter label / clear button visibility refreshes
	CRect rc;
	GetClientRect(&rc);
	if (rc.Width() > 0 && rc.Height() > 0)
		SendMessage(WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.Width(), rc.Height()));
	OutputDebugStringW(L"[XBRL] ApplyFilter: done\n");
}

void CNavPage::OnFilterChanged()
{
	ApplyFilter();
}

int CNavPage::GetFilterPanelHeight() const
{
	if (m_pFilterPanel && m_pFilterPanel->GetSafeHwnd())
	{
		CRect rc; m_pFilterPanel->GetWindowRect(&rc);
		return rc.Height();
	}
	return 0;
}

void CNavPage::SetFilterPanelHeight(int newHeight)
{
	m_userFilterHeight = max(24, newHeight);
	CRect rc; GetClientRect(&rc);
	if (rc.Width() > 0 && rc.Height() > 0)
		SendMessage(WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.Width(), rc.Height()));
}

int CNavPage::GetDetailsPanelHeight() const
{
	if (m_pFactDetails && m_pFactDetails->GetSafeHwnd())
	{
		CRect rc; m_pFactDetails->GetWindowRect(&rc);
		return rc.Height();
	}
	return 0;
}

void CNavPage::SetDetailsPanelHeight(int newHeight)
{
	m_userDetailsHeight = max(40, newHeight);
	CRect rc; GetClientRect(&rc);
	if (rc.Width() > 0 && rc.Height() > 0)
		SendMessage(WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.Width(), rc.Height()));
}

void CNavPage::OnClearFilter()
{
	if (m_pFilterPanel)
		m_pFilterPanel->ClearSelection();
	ApplyFilter();
}

void CNavPage::SaveFactset()
{
  if (!m_factset.IsLoaded())
	{
		AfxMessageBox(L"Load a factset JSON before saving.");
		return;
	}

	CFileDialog dlg(FALSE, L"json", L"edited-factset.json", OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, L"XBRL factset JSON (*.json)|*.json|All files (*.*)|*.*||", this);
	if (dlg.DoModal() != IDOK)
	{
		return;
	}

	CString error;
	if (!m_factset.SaveToFile(dlg.GetPathName(), error))
	{
		AfxMessageBox(error);
		return;
	}
	ShowStatus(L"Saved edited factset JSON.");
}

void CNavPage::UpdateFactValue()
{
	const int factIndex = m_pTreeCtrl->GetSelectedFactIndex();
	if (factIndex < 0)
	{
		AfxMessageBox(L"Select a fact first.");
		return;
	}

	CString value;
	m_pFactValueEdit->GetWindowText(value);
	CString error;
	if (!m_factset.SetFactValue(static_cast<size_t>(factIndex), value, error))
	{
		AfxMessageBox(error);
		return;
	}
	RefreshDetails();
	ShowStatus(L"Updated selected fact value. Use Save as to write the factset JSON.");
}

void CNavPage::OnTreeSelectionChanged(NMHDR* pNMHDR, LRESULT* pResult)
{
	UNREFERENCED_PARAMETER(pNMHDR);
	OutputDebugStringW(L"[XBRL] OnTreeSelectionChanged: enter\n");
	RefreshDetails();
	if (pResult) *pResult = 0;
}

// Called on the UI thread (via PostMessage from OnDidParsePage).
// wParam = pageIndex. Safe to walk FPD_Page objects here.
LRESULT CNavPage::OnBuildPageRects(WPARAM wParam, LPARAM /*lParam*/)
{
	const int pageIndex = static_cast<int>(wParam);
	CString dbg;
	dbg.Format(L"[XBRL] OnBuildPageRects: page %d\n", pageIndex);
	OutputDebugStringW(dbg);
	FR_Document doc = m_pTreeCtrl->GetPDFDoc();
	if (doc == NULL)
	{
		OutputDebugStringW(L"[XBRL] OnBuildPageRects: no PDF doc\n");
		return 0;
	}
	FR_DocView docView = FRDocGetCurrentDocView(doc);
	if (docView == NULL)
	{
		OutputDebugStringW(L"[XBRL] OnBuildPageRects: no docView\n");
		return 0;
	}
	const int visibleCount = FRDocViewCountVisiblePageViews(docView);
	dbg.Format(L"[XBRL] OnBuildPageRects: %d visible views, seeking page %d\n", visibleCount, pageIndex);
	OutputDebugStringW(dbg);
	for (int v = 0; v < visibleCount; ++v)
	{
		FR_PageView pv = FRDocViewGetVisiblePageView(docView, v);
		if (pv == NULL)
		{
			continue;
		}
		if (FRPageViewGetPageIndex(pv) == pageIndex)
		{
			FPD_Page pdPage = FRPageViewGetPDPage(pv);
			dbg.Format(L"[XBRL] OnBuildPageRects: found page view, pdPage=%p\n", (void*)pdPage);
			OutputDebugStringW(dbg);
			BuildPageRectsFromPDPage(pageIndex, pdPage);
			// Always materialize a cache entry so OnDraw won't keep re-posting
			// build requests for pages that legitimately have no fact rects.
			if (m_pageFactCache.find(pageIndex) == m_pageFactCache.end())
			{
				m_pageFactCache[pageIndex];
			}
			// Repaint so the new rects are drawn.
			FRDocViewDrawNow(docView);
			break;
		}
	}
	return 0;
}

void CNavPage::ShowSelectedFactOnPdf()
{
	const int factIndex = m_pTreeCtrl->GetSelectedFactIndex();
	if (factIndex < 0 || static_cast<size_t>(factIndex) >= m_factset.Facts().size())
	{
		AfxMessageBox(L"Select a fact first.");
		return;
	}

	// Update the clicked-fact state so OnDraw highlights this fact in blue.
	OnPdfFactsClicked({ factIndex });

	const XbrlFactRecord& fact = m_factset.Facts()[factIndex];
	NavigateToFact(fact);
	HighlightFactLocators(fact);
}

void CNavPage::NavigateToFact(const XbrlFactRecord& fact)
{
   FR_Document doc = m_pTreeCtrl->GetPDFDoc();
	if (fact.locators.empty() || doc == NULL)
	{
		return;
	}

   FR_DocView docView = FRDocGetCurrentDocView(doc);
	if (docView == NULL)
	{
		return;
	}

	const int pageIndex = max(0, fact.locators[0].page - 1);

	// Only call GotoPageView when we need to change pages. Calling it while
	// already on the target page confuses Foxit's navigation history and
	// prevents subsequent cross-page navigations from working.
	FR_PageView curPv = FRDocViewGetCurrentPageView(docView);
	const int curPage = (curPv != NULL) ? FRPageViewGetPageIndex(curPv) : -1;
	const bool pageChanged = (curPage != pageIndex);
	if (pageChanged)
	{
		FRDocViewGotoPageView(docView, pageIndex);
	}

	// Scroll to the fact's top-left within the page if we already have its
	// cached rect (avoids zoom change unlike GotoPageViewByRect). If the rect
	// cache isn't ready yet, still jump to the top of the target page so the
	// user is taken to the correct page immediately.
	FS_FLOAT destLeft = 0.0f;
	FS_FLOAT destTop  = 0.0f;
	bool hasPos = false;
	const std::vector<FactRect>& rects = GetFactRectsForPage(pageIndex);
	for (const FactRect& fr : rects)
	{
		for (int fi : fr.factIndices)
		{
			if (fi == m_pTreeCtrl->GetSelectedFactIndex())
			{
				destLeft = fr.pageRect.left;
				destTop  = fr.pageRect.top;
				hasPos   = true;
				break;
			}
		}
		if (hasPos) break;
	}
	if (hasPos)
	{
		FRDocViewGotoPageViewByPoint(docView, pageIndex, destLeft, destTop);
	}
	else if (pageChanged)
	{
		FRDocViewGotoPageViewByPoint(docView, pageIndex, 0.0f, 0.0f);
	}
}

void CNavPage::HighlightFactLocators(const XbrlFactRecord& fact)
{
	FR_Document doc = m_pTreeCtrl->GetPDFDoc();
	if (doc == NULL || fact.locators.empty())
	{
		return;
	}

	FR_DocView docView = FRDocGetCurrentDocView(doc);
	if (docView == NULL)
	{
		return;
	}

	const int pageIndex = max(0, fact.locators[0].page - 1);

	// If the rect cache for this page isn't built yet, queue it.
	if (m_pageFactCache.find(pageIndex) == m_pageFactCache.end() && GetSafeHwnd() != NULL)
	{
		::PostMessage(GetSafeHwnd(), WM_XBRL_BUILD_PAGE_RECTS,
			static_cast<WPARAM>(pageIndex), 0);
	}

	// Repaint so the selection highlight (drawn by XbrlPdfTool::OnDraw) refreshes.
	FRDocViewDrawNow(docView);
}

bool CNavPage::BuildMcidRects(const XbrlFactRecord& fact, std::vector<FS_FloatRect>& rects)
{
	if (fact.locators.empty())
	{
		return false;
	}

	// Collect the fact index from m_factset.Facts().
	const std::vector<XbrlFactRecord>& facts = m_factset.Facts();
	int factIdx = -1;
	for (size_t f = 0; f < facts.size(); ++f)
	{
		if (&facts[f] == &fact)
		{
			factIdx = static_cast<int>(f);
			break;
		}
	}
	if (factIdx < 0)
	{
		return false;
	}

	const int pageIndex = max(0, fact.locators[0].page - 1);
	const std::vector<FactRect>& cached = GetFactRectsForPage(pageIndex);
	for (const FactRect& r : cached)
	{
		if (std::find(r.factIndices.begin(), r.factIndices.end(), factIdx) != r.factIndices.end())
		{
			rects.push_back(r.pageRect);
		}
	}
	return !rects.empty();
}

void CNavPage::RefreshDetails()
{
	OutputDebugStringW(L"[XBRL] RefreshDetails: enter\n");
	if (m_pTreeCtrl == NULL || m_pTreeCtrl->GetSafeHwnd() == NULL) return;
	const int factIndex = m_pTreeCtrl->GetSelectedFactIndex();
	if (factIndex < 0 || static_cast<size_t>(factIndex) >= m_factset.Facts().size())
	{
		return;
	}

	const XbrlFactRecord& fact = m_factset.Facts()[factIndex];
	CString details = FormatFactDetails(fact, CString(), m_mcidText);
	if (m_pFactDetails && m_pFactDetails->GetSafeHwnd())
		m_pFactDetails->SetWindowText(details);
	if (m_pFactValueEdit && m_pFactValueEdit->GetSafeHwnd())
		m_pFactValueEdit->SetWindowText(CString(CA2T(fact.value.c_str(), CP_UTF8)));
	OutputDebugStringW(L"[XBRL] RefreshDetails: done\n");
}

void CNavPage::ShowStatus(const CString& message)
{
	m_pFactDetails->SetWindowText(message);
}


void CNavPage::RebuildPageFactCache()
{
	m_pageFactCache.clear();
	m_mcidFactMap.clear();
	m_mcidText.clear();
	m_clickedFactIndices.clear();
	m_clickedSelected = -1;
	UpdateFactNavButtons();

	const std::vector<XbrlFactRecord>& facts = m_factset.Facts();
	CString dbg;
	dbg.Format(L"[XBRL] RebuildPageFactCache: %zu facts\n", facts.size());
	OutputDebugStringW(dbg);

	// Build pure data map: page -> mcid -> factIndices.
	// No Foxit SDK calls here at all — Foxit owns those pages.
	for (size_t f = 0; f < facts.size(); ++f)
	{
		for (const XbrlPdfLocator& loc : facts[f].locators)
		{
			if (loc.mcid >= 0)
			{
				const int pageIndex = loc.page - 1;
				m_mcidFactMap[pageIndex][loc.mcid].push_back(static_cast<int>(f));
			}
		}
	}
	dbg.Format(L"[XBRL] RebuildPageFactCache: mcidFactMap has %zu pages\n", m_mcidFactMap.size());
	OutputDebugStringW(dbg);
	// OnDidParsePage only fires when Foxit parses a page. If the PDF was
	// already open before the factset loaded, those callbacks have already
	// fired (with no map data) and won't fire again. We must rebuild the
	// rect cache for currently visible pages — but NEVER walk FPD_Page
	// objects synchronously from this call site (that re-enters Foxit and
	// crashes). Instead, post the same UI-thread message OnDidParsePage uses.
	FR_Document doc = m_pTreeCtrl->GetPDFDoc();
	if (doc == NULL)
	{
		return;
	}
	FR_DocView dv = FRDocGetCurrentDocView(doc);
	if (dv == NULL)
	{
		return;
	}
	const int visibleCount = FRDocViewCountVisiblePageViews(dv);
	CString dbg2;
	dbg2.Format(L"[XBRL] RebuildPageFactCache: %d visible page views\n", visibleCount);
	OutputDebugStringW(dbg2);
	for (int v = 0; v < visibleCount; ++v)
	{
		FR_PageView pv = FRDocViewGetVisiblePageView(dv, v);
		if (pv == NULL)
		{
			continue;
		}
		const int pageIndex = FRPageViewGetPageIndex(pv);
		dbg2.Format(L"[XBRL] RebuildPageFactCache: posting WM_XBRL_BUILD_PAGE_RECTS for page %d\n", pageIndex);
		OutputDebugStringW(dbg2);
		if (GetSafeHwnd() != NULL)
		{
			::PostMessage(GetSafeHwnd(), WM_XBRL_BUILD_PAGE_RECTS,
				static_cast<WPARAM>(pageIndex), 0);
		}
	}
}

// Called from XbrlPdfTool::OnDraw when Foxit gives us an already-loaded page view.
// We use Foxit's own FPD_Page (no load/destroy) to extract MCID bounding rects.
// Tagged PDFs (like Apple 10-K) nest text objects inside Form XObjects, so we
// must recurse: FPDPageCountObjects only returns top-level objects.

// Helper: accumulate MCID bounding rects from a single content stream.
// Handles Form XObject nesting (tagged PDFs nest text inside Form XObjects).
static void CollectMcidRects(
	const std::map<int, std::vector<int>>& mcidToFacts,
	std::map<int, FS_FloatRect>& mcidRects,
	std::map<int, std::wstring>& mcidText,
	FPD_PageObject obj,
	int depth)
{
	if (depth > 4) return;

	const FS_INT32 type = FPDPageObjectGetType(obj);

	if (type == FPD_PAGEOBJ_FORM)
	{
		FPD_Form form = FPDFormObjectGetForm(obj);
		if (form == NULL) return;
		const FS_INT32 subCount = static_cast<FS_INT32>(FPDFormCountObjects(form));
		for (FS_INT32 j = 0; j < subCount; ++j)
		{
			FPD_PageObject subObj = FPDFormGetObjectByIndex(form, j);
			if (subObj != NULL)
				CollectMcidRects(mcidToFacts, mcidRects, mcidText, subObj, depth + 1);
		}
		return;
	}

	if (type != FPD_PAGEOBJ_TEXT) return;

	// FPDPageObjectGetContentMark requires a pre-allocated FPD_ContentMark.
	FPD_ContentMark mark = FPDContentMarkNew();
	if (mark == NULL) return;
	FPDPageObjectGetContentMark(obj, &mark);
	const FS_BOOL isNull = FPDContentMarkIsNull(mark);
	const int mcid = isNull ? -1 : FPDContentMarkGetMCID(mark);
	FPDContentMarkDestroy(mark);
	if (isNull || mcidToFacts.find(mcid) == mcidToFacts.end()) return;

	FS_FloatRect r = FPDPageObjectGetOriginalBBox(obj);
	if (r.right <= r.left && r.top <= r.bottom) return;

	auto exist = mcidRects.find(mcid);
	if (exist == mcidRects.end())
	{
		mcidRects[mcid] = r;
	}
	else
	{
		FS_FloatRect& u = exist->second;
		u.left   = min(u.left,   r.left);
		u.bottom = min(u.bottom, r.bottom);
		u.right  = max(u.right,  r.right);
		u.top    = max(u.top,    r.top);
	}

	// Extract the text inside this text object and append it to the MCID text.
	// Mirrors model-pdf-viewer.html's pageFactTextValues fallback: if a fact has
	// MCID locators, the displayed value is the concatenation of those MCIDs'
	// text on the page.
	FPD_Font font = FPDTextObjectGetFont(obj);
	const FS_INT32 charCount = FPDTextObjectCountChars(obj);
	std::wstring& accum = mcidText[mcid];
	if (font != NULL && charCount > 0)
	{
		FS_WideString wide = FSWideStringNew();
		for (FS_INT32 ci = 0; ci < charCount; ++ci)
		{
			FS_DWORD charcode = 0;
			FS_FLOAT kerning = 0.0f;
			FPDTextObjectGetCharInfo(obj, ci, &charcode, &kerning);
			if (charcode == static_cast<FS_DWORD>(-1)) continue;
			FSWideStringEmpty(wide);
			FPDFontUnicodeFromCharCode(font, charcode, &wide);
			FS_LPCWSTR p = FSWideStringCastToLPCWSTR(wide);
			if (p != NULL && *p != L'\0') accum.append(p);
		}
		FSWideStringDestroy(wide);
	}
}

void CNavPage::BuildPageRectsFromPDPage(int pageIndex, FPD_Page page)
{
	CString dbg;
	if (page == NULL)
	{
		dbg.Format(L"[XBRL] BuildPageRectsFromPDPage: page %d - NULL FPD_Page\n", pageIndex);
		OutputDebugStringW(dbg);
		return;
	}
	auto mapIt = m_mcidFactMap.find(pageIndex);
	if (mapIt == m_mcidFactMap.end())
	{
		dbg.Format(L"[XBRL] BuildPageRectsFromPDPage: page %d - no facts on this page\n", pageIndex);
		OutputDebugStringW(dbg);
		return;
	}
	// Already built for this page during this session.
	if (m_pageFactCache.find(pageIndex) != m_pageFactCache.end())
	{
		dbg.Format(L"[XBRL] BuildPageRectsFromPDPage: page %d - already cached\n", pageIndex);
		OutputDebugStringW(dbg);
		return;
	}
	dbg.Format(L"[XBRL] BuildPageRectsFromPDPage: page %d - building rects from %zu MCIDs\n", pageIndex, mapIt->second.size());
	OutputDebugStringW(dbg);

	const std::map<int, std::vector<int>>& mcidToFacts = mapIt->second;

	std::map<int, FS_FloatRect> mcidRects;
	std::map<int, std::wstring>& mcidText = m_mcidText[pageIndex];
	const FS_INT32 objectCount = static_cast<FS_INT32>(FPDPageCountObjects(page));
	dbg.Format(L"[XBRL] BuildPageRectsFromPDPage: page %d - FPDPageCountObjects=%d\n", pageIndex, objectCount);
	OutputDebugStringW(dbg);
	for (FS_INT32 i = 0; i < objectCount; ++i)
	{
		FPD_PageObject obj = FPDPageGetObjectByIndex(page, i);
		if (obj != NULL)
			CollectMcidRects(mcidToFacts, mcidRects, mcidText, obj, 0);
	}

	std::vector<FactRect>& bucket = m_pageFactCache[pageIndex];
	for (auto& kv : mcidRects)
	{
		FactRect fr;
		fr.pageIndex = pageIndex;
		fr.pageRect  = kv.second;
		fr.factIndices = mcidToFacts.at(kv.first);
		bucket.push_back(fr);
	}
	CString dbgEnd;
	dbgEnd.Format(L"[XBRL] BuildPageRectsFromPDPage: page %d - built %zu rects from %zu matched MCIDs\n",
		pageIndex, bucket.size(), mcidRects.size());
	OutputDebugStringW(dbgEnd);
}

const std::vector<CNavPage::FactRect>& CNavPage::GetFactRectsForPage(int pageIndex)
{
	// Pure cache lookup — no SDK calls. Safe to call from OnDraw.
	auto it = m_pageFactCache.find(pageIndex);
	if (it != m_pageFactCache.end())
	{
		return it->second;
	}
	static const std::vector<CNavPage::FactRect> s_empty;
	return s_empty;
}

bool CNavPage::IsPageRectsCached(int pageIndex) const
{
	return m_pageFactCache.find(pageIndex) != m_pageFactCache.end();
}

FR_Document CNavPage::GetFRDoc() const
{
	return m_pTreeCtrl->GetPDFDoc();
}

bool CNavPage::HitTestPage(int pageIndex, const FS_FloatPoint& pagePoint, std::vector<int>& outFactIndices)
{
	const std::vector<FactRect>& rects = GetFactRectsForPage(pageIndex);
	std::set<int> hits;
	for (const FactRect& r : rects)
	{
		const FS_FloatRect& pr = r.pageRect;
		if (pagePoint.m_PointX >= pr.left && pagePoint.m_PointX <= pr.right &&
			pagePoint.m_PointY >= pr.bottom && pagePoint.m_PointY <= pr.top)
		{
			for (int fi : r.factIndices)
			{
				hits.insert(fi);
			}
		}
	}
	outFactIndices.assign(hits.begin(), hits.end());
	return !outFactIndices.empty();
}

void CNavPage::OnPdfFactsClicked(const std::vector<int>& factIndices)
{
	CString dbg;
	dbg.Format(L"[XBRL] OnPdfFactsClicked: %zu hits\n", factIndices.size());
	OutputDebugStringW(dbg);
	m_clickedFactIndices = factIndices;
	m_clickedSelected = factIndices.empty() ? -1 : 0;
	RefreshClickedFactDetails();
	UpdateFactNavButtons();
}

int CNavPage::GetSelectedClickedFactIndex() const
{
	if (m_clickedSelected < 0 || m_clickedSelected >= static_cast<int>(m_clickedFactIndices.size()))
	{
	 return -1;
	}
	return m_clickedFactIndices[m_clickedSelected];
}

void CNavPage::OnFactPrev()
{
	if (m_clickedSelected > 0)
	{
		--m_clickedSelected;
		RefreshClickedFactDetails();
		UpdateFactNavButtons();
		XbrlPdfTool::InvalidateAll();
	}
}

void CNavPage::OnFactNext()
{
	if (m_clickedSelected >= 0 && m_clickedSelected + 1 < static_cast<int>(m_clickedFactIndices.size()))
	{
		++m_clickedSelected;
		RefreshClickedFactDetails();
		UpdateFactNavButtons();
		XbrlPdfTool::InvalidateAll();
	}
}

void CNavPage::UpdateFactNavButtons()
{
	const int count = static_cast<int>(m_clickedFactIndices.size());
	m_pFactPrevBtn->EnableWindow(count > 1 && m_clickedSelected > 0);
	m_pFactNextBtn->EnableWindow(count > 1 && m_clickedSelected + 1 < count);
}

void CNavPage::RefreshClickedFactDetails()
{
	OutputDebugStringW(L"[XBRL] RefreshClickedFactDetails: enter\n");
	const int factIndex = GetSelectedClickedFactIndex();
	if (factIndex < 0 || static_cast<size_t>(factIndex) >= m_factset.Facts().size())
	{
		return;
	}

	const XbrlFactRecord& fact = m_factset.Facts()[factIndex];
	CString header;
	if (m_clickedFactIndices.size() > 1)
	{
		header.Format(L"PDF selection: fact %d of %zu\r\n", m_clickedSelected + 1, m_clickedFactIndices.size());
	}
	CString details = FormatFactDetails(fact, header, m_mcidText);
	if (m_pFactDetails && m_pFactDetails->GetSafeHwnd())
		m_pFactDetails->SetWindowText(details);
	if (m_pFactValueEdit && m_pFactValueEdit->GetSafeHwnd())
		m_pFactValueEdit->SetWindowText(CString(CA2T(fact.value.c_str(), CP_UTF8)));
	OutputDebugStringW(L"[XBRL] RefreshClickedFactDetails: done\n");
}

void CNavPage::TogglePdfSelectTool()
{
	if (XbrlPdfTool::IsActive())
	{
		XbrlPdfTool::Deactivate();
		m_pPdfSelectBtn->SetWindowText(_T("PDF Select"));
		ShowStatus(L"PDF select tool disabled.");
	}
	else
	{
		XbrlPdfTool::Activate();
		m_pPdfSelectBtn->SetWindowText(_T("PDF Select (on)"));
		ShowStatus(L"Click an outlined fact region in the PDF to select facts.");
	}
	XbrlPdfTool::InvalidateAll();
}

std::vector<CNavPage*> CNavPage::GetAllNavPages()
{
	return g_NavPages;
}


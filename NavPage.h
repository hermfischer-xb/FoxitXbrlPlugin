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

#ifndef _NAVPAGE_H_
#define _NAVPAGE_H_

#include "XbrlOimJson.h"
#include <map>
#include <set>
#include <vector>

using namespace std;

//BOOL __declspec(dllexport) FX_InitBookmarkPanel(HMODULE hModule, IFX_PanelToolMgr* pMgr )
#define  ID_PAGE 65003
class CMyTreeCtrl;
class CNavPage;

// Thin horizontal splitter that lets the user resize a panel above it.
class CFilterSplitter : public CWnd
{
	virtual ULONG GetGestureStatus(CPoint) { return 0; }
public:
	enum class Kind { Filter, Details };
	CFilterSplitter() : m_kind(Kind::Filter), m_dragging(false), m_dragStartY(0), m_dragStartHeight(0) {}
	void SetKind(Kind k) { m_kind = k; }
	DECLARE_MESSAGE_MAP()
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
private:
	Kind m_kind;
	bool m_dragging;
	int  m_dragStartY;       // screen Y where drag began
	int  m_dragStartHeight;  // panel height when drag began
};

// ---------------------------------------------------------------------------
// CFilterPanel — collapsible accordion listing cubes and networks.
// Renders its own items as owner-drawn rows; notifies the parent CNavPage
// via WM_COMMAND with IDC_FILTER_PANEL when the selection changes.
// ---------------------------------------------------------------------------
class CFilterPanel : public CWnd
{
	virtual ULONG GetGestureStatus(CPoint) { return 0; }
public:
	// Filter types
	enum class FilterKind { None, Cube, Network };

	struct FilterEntry
	{
		FilterKind kind;
		std::string name;   // qname
		std::string label;  // display label
		int factCount = 0;
	};

	CFilterPanel();
	virtual ~CFilterPanel();

	// Populate from model index. conceptFacts maps concept qname -> fact indices.
	void SetModel(const XbrlModelIndex* model,
				  const std::map<std::string, std::vector<int>>* conceptFacts);

	FilterKind GetActiveKind() const { return m_activeKind; }
	const std::string& GetActiveName() const { return m_activeName; }
	void ClearSelection();

	// Total height needed to show all (expanded) sections and items.
	int ContentHeight() const;
	// Back-compat alias used by layout code.
	int PreferredHeight() const { return ContentHeight(); }

	DECLARE_MESSAGE_MAP()
protected:
	afx_msg void OnPaint();
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pSB);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);

private:
	struct Section
	{
		std::string title;
		bool collapsed = false;
		std::vector<FilterEntry> entries;
	};

	void RebuildSections();
	void HitTest(CPoint pt, int& outSection, int& outItem) const;
	int  RowHeight() const { return 26; }
	int  HeaderHeight() const { return 24; }
	void UpdateScrollBar();
	void ScrollTo(int newY);

	const XbrlModelIndex*                        m_model = nullptr;
	const std::map<std::string, std::vector<int>>* m_conceptFacts = nullptr;
	std::vector<Section>                         m_sections;
	FilterKind                                   m_activeKind = FilterKind::None;
	std::string                                  m_activeName;
	int                                          m_scrollY = 0; // pixels scrolled down
	CFont                                        m_itemFont;
	CFont                                        m_headerFont;
	CFont                                        m_badgeFont;
	void EnsureFonts();
};

class CMyTreeCtrl : public CTreeCtrl
{
virtual ULONG GetGestureStatus(CPoint ptTouch) { return 0;}

public:
	CMyTreeCtrl(FR_Document pDoc);
	virtual ~CMyTreeCtrl();

	void SetFactset(XbrlFactsetDocument* pFactset);
	// Pass an optional allowedFactIndices set to show only those facts.
	// Passing nullptr shows all facts.
	void RefreshFacts(const std::set<int>* allowedFactIndices = nullptr);
	int GetSelectedFactIndex() const;
	FR_Document GetPDFDoc() const { return m_pDoc; }

	DECLARE_MESSAGE_MAP()
protected:
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnDestroy();
	afx_msg void OnPaint();
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg int  OnCreate(LPCREATESTRUCT lpCreateStruct);
private:
	FR_Document m_pDoc;
	XbrlFactsetDocument* m_pFactset;
	std::map<HTREEITEM, int> m_mapItemsFacts;
};

#define IDC_MYBTN_LOADFACTSET	0x1001
#define IDC_MYBTN_LOADMODEL		0x1002
#define IDC_MYBTN_SAVEFACTSET	0x1003
#define IDC_MYTREECTRL			0x1004
#define IDC_FACT_VALUE_EDIT		0x1005
#define IDC_MYBTN_UPDATEFACT	0x1006
#define IDC_FACT_DETAILS		0x1007
#define IDC_MYBTN_SHOWONPDF		0x1008
#define IDC_MYBTN_PDFSELECT		0x1009
#define IDC_MYBTN_FACTPREV		0x100A
#define IDC_MYBTN_FACTNEXT		0x100B
#define IDC_FILTER_PANEL		0x100C
#define IDC_FILTER_LABEL		0x100D
#define IDC_MYBTN_CLEARFILTER	0x100E
#define IDC_FILTER_SPLITTER		0x100F
#define IDC_DETAILS_SPLITTER	0x1010
// Posted by OnDidParsePage (Foxit callback thread) to build rect cache on UI thread.
#define WM_XBRL_BUILD_PAGE_RECTS  (WM_APP + 1)

class CNavPage : public CWnd
{
virtual ULONG GetGestureStatus(CPoint ptTouch) { return 0;}
	friend class CMyTreeCtrl;
public:
	CNavPage(FR_Document pDoc);
	virtual ~CNavPage();

	// Used by XbrlPdfTool to draw outlines / hit-test clicks against fact regions.
	struct FactRect
	{
		int pageIndex;            // 0-based PDF page index
		FS_FloatRect pageRect;    // rectangle in PDF page coordinates
		std::vector<int> factIndices; // indices into m_factset.Facts() that share this rect
	};
	const std::vector<FactRect>& GetFactRectsForPage(int pageIndex);
	bool IsPageRectsCached(int pageIndex) const;
	const XbrlFactsetDocument& GetFactset() const { return m_factset; }
	FR_Document GetFRDoc() const;
	bool HitTestPage(int pageIndex, const FS_FloatPoint& pagePoint, std::vector<int>& outFactIndices);
	void OnPdfFactsClicked(const std::vector<int>& factIndices);
	const std::vector<int>& GetSelectedClickedFacts() const { return m_clickedFactIndices; }
	int GetSelectedClickedFactIndex() const;

	// Returns all currently registered NavPage instances (for the tool's draw callback).
	static std::vector<CNavPage*> GetAllNavPages();

	// Called by CFilterSplitter while the user drags the splitter handle.
	void SetFilterPanelHeight(int newHeight);
	int  GetFilterPanelHeight() const;
	void SetDetailsPanelHeight(int newHeight);
	int  GetDetailsPanelHeight() const;

	DECLARE_MESSAGE_MAP()
protected:
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnDestroy();
	afx_msg void OnPaint();
	afx_msg int  OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);

	afx_msg void LoadFactset();
	afx_msg void LoadModel();
	afx_msg void SaveFactset();
	afx_msg void UpdateFactValue();
	afx_msg void ShowSelectedFactOnPdf();
	afx_msg void TogglePdfSelectTool();
	afx_msg void OnFactPrev();
	afx_msg void OnFactNext();
	afx_msg void OnTreeSelectionChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg LRESULT OnBuildPageRects(WPARAM wParam, LPARAM lParam);
	afx_msg void OnFilterChanged();   // IDC_FILTER_PANEL notification
	afx_msg void OnClearFilter();     // IDC_MYBTN_CLEARFILTER
private:
	void RefreshDetails();
	void ShowStatus(const CString& message);
	void NavigateToFact(const XbrlFactRecord& fact);
	void HighlightFactLocators(const XbrlFactRecord& fact);
	bool BuildMcidRects(const XbrlFactRecord& fact, std::vector<FS_FloatRect>& rects);
	void RebuildPageFactCache();
	void RefreshClickedFactDetails();
	void ApplyFilter();   // rebuilds tree from current filter panel selection
	// Returns concept -> fact-index list from the loaded factset.
	std::map<std::string, std::vector<int>> BuildConceptFactMap() const;
public:
	void BuildPageRectsFromPDPage(int pageIndex, FPD_Page page);
private:
	void UpdateFactNavButtons();

	CButton       *m_pLoadFactsetBtn;
	CButton       *m_pLoadModelBtn;
	CButton       *m_pSaveFactsetBtn;
	CButton       *m_pUpdateFactBtn;
	CButton       *m_pShowOnPdfBtn;
	CButton       *m_pPdfSelectBtn;
	CButton       *m_pFactPrevBtn;
	CButton       *m_pFactNextBtn;
	CButton       *m_pClearFilterBtn;
	CEdit         *m_pFactValueEdit;
	CEdit         *m_pFactDetails;
	CStatic       *m_pFilterLabel;
	CStatic       *m_pFactsLabel;
	CMyTreeCtrl   *m_pTreeCtrl;
	CFilterPanel  *m_pFilterPanel;
	CFilterSplitter *m_pFilterSplitter;
	CFilterSplitter *m_pDetailsSplitter;
	int           m_userFilterHeight; // -1 = auto, else pixels chosen via splitter
	int           m_userDetailsHeight; // -1 = auto, else pixels chosen via splitter
	XbrlFactsetDocument m_factset;
	XbrlModelIndex m_modelIndex;
	CString m_modelPath;

	// concept qname -> fact indices (rebuilt when factset or model changes)
	std::map<std::string, std::vector<int>> m_conceptFactMap;

	// page index -> list of distinct FactRects (each rect can map to multiple facts).
	std::map<int, std::vector<FactRect>> m_pageFactCache;
	// page index -> mcid -> fact indices (pure data, no SDK calls).
	std::map<int, std::map<int, std::vector<int>>> m_mcidFactMap;
	// page index -> mcid -> concatenated unicode text extracted from the PDF
	// (built lazily alongside m_pageFactCache when each page is parsed).
	std::map<int, std::map<int, std::wstring>> m_mcidText;
	// facts the user clicked on the PDF (indices into m_factset.Facts()).
	std::vector<int> m_clickedFactIndices;
	int m_clickedSelected;
};

#endif
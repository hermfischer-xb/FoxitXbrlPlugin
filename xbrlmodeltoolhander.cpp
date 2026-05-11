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
#include "xbrlmodeltoolhander.h"
#include "resource.h"

FS_DIBitmap      CXbrlModelToolHandler::m_pPanelIcon = NULL;

std::vector<CXbrlModelPanelView*> CXbrlModelToolHandler::m_PanelViewArray;

/*Get the icon from file.*/
FS_DIBitmap GetBmpFromRes(UINT uID)
{
    HINSTANCE hInstOld = AfxGetResourceHandle();
    AfxSetResourceHandle(AfxGetInstanceHandle());
    HRSRC hRes = ::FindResource(AfxGetInstanceHandle(), MAKEINTRESOURCE(uID), _T("pdf"));
    if (hRes == NULL) return NULL;
    DWORD dwLength = ::SizeofResource(AfxGetInstanceHandle(), hRes);
    HGLOBAL hGlobal = ::LoadResource(AfxGetInstanceHandle(), hRes);
    if (hGlobal == NULL) return NULL;
    LPVOID pData = ::LockResource(hGlobal);
    if (pData == NULL) return NULL;
    AfxSetResourceHandle(hInstOld);

    //create bmp
    FS_DIBitmap pBmp = FSDIBitmapNew();
    FSDIBitmapCreate(pBmp, 24, 24, FS_DIB_Argb, NULL, 0);
    FSDIBitmapClear(pBmp, 0xffffff);
    FPD_RenderDevice pDC = FPDFxgeDeviceNew();
    FPDFxgeDeviceAttach(pDC, pBmp, 0);
    FPD_Document pPDFDoc = FPDDocOpenMemDocument(pData, dwLength, NULL);
    FPD_Object pDict = FPDDocGetPage(pPDFDoc, 0);
    FPD_Page pPage = FPDPageNew();
    FPDPageLoad(pPage, pPDFDoc, pDict, TRUE);
    FPDPageParseContent(pPage, NULL);
    FS_AffineMatrix matrix = FPDPageGetDisplayMatrix(pPage, 0, 0, 24, 24, 0);
    FPD_RenderContext pContext = FPDRenderContextNew(pPage, TRUE);
    FPDRenderContextAppendPage(pContext, pPage, matrix);
    FPDRenderContextRender(pContext, pDC, NULL, NULL);
    FPDRenderContextDestroy(pContext);
    FPDPageDestroy(pPage);
    FPDDocClose(pPDFDoc);
    FPDFxgeDeviceDestroy(pDC);

    return pBmp;
}

CXbrlModelToolHandler::CXbrlModelToolHandler()
{
}

CXbrlModelToolHandler::~CXbrlModelToolHandler()
{
    if(m_pPanelIcon)
        FSDIBitmapDestroy(m_pPanelIcon);
}

FS_LPSTR CXbrlModelToolHandler::Tool_GetName(FS_LPVOID clientData)
{
    return "XbrlModel_Editor";
}

FS_LPCWSTR CXbrlModelToolHandler::Tool_GetTitle(FS_LPVOID clientData)
{
  return L"XBRL Editor";
}

void CXbrlModelToolHandler::Tool_InitNewView(FS_LPVOID clientData, FPD_Document pDocument, FS_HWND hParent)
{
    CXbrlModelPanelView* pView = new CXbrlModelPanelView(pDocument);
    if (pView)
    {
        pView->Init(pDocument, hParent);
        m_PanelViewArray.push_back(pView);
    }
    return;
}

void CXbrlModelToolHandler::Tool_CloseView(FS_LPVOID clientData, FS_HWND window, FPD_Document doc)
{
    int nCount = m_PanelViewArray.size();
    for (int i=0; i<nCount; i++)
    {
        CXbrlModelPanelView* pPanelView = m_PanelViewArray.at(i);
        if(pPanelView->GetPDFDoc() == doc)
        {
            m_PanelViewArray.erase(m_PanelViewArray.begin() + i);
            return;
        }
    }
}

void CXbrlModelToolHandler::Tool_SetActiveView(FS_LPVOID clientData, FPD_Document doc, FS_HWND window)
{

}

void CXbrlModelToolHandler::Tool_GetButtonTip(FS_LPVOID clientData, FS_WideString *csOutTip)
{
    FSWideStringFill(*csOutTip, L"Open the XBRL model/factset editor");
}

FS_DIBitmap CXbrlModelToolHandler::Tool_PanelViewGetButtonIconUnion(FS_LPVOID clientData, FS_APPMODE mode, FS_BTNSTATE state, FS_ICONSIZE size)
{
    if (m_pPanelIcon == NULL)
    {
        m_pPanelIcon = GetBmpFromRes(IDR_ICON_ARELLE);
    }

    return m_pPanelIcon;
}

FS_HWND CXbrlModelToolHandler::Tool_PanelViewOnGetHwnd(FS_LPVOID clientData, FPD_Document doc, FS_HWND parent)
{
    CXbrlModelPanelView* pView = Tool_GetView(doc, parent);
    if(pView)
      return  pView->GetHwnd();
    return NULL;
}

FS_HWND CXbrlModelToolHandler::Tool_PanelViewOnPanelActive(FS_LPVOID clientData, FPD_Document doc, FS_HWND parent)
{
    CXbrlModelPanelView* pView = Tool_GetView(doc, parent);
    if(pView)
    {
       pView->OnPanelActive();
       return  pView->GetHwnd();
    }
    return NULL;
}

CXbrlModelPanelView *CXbrlModelToolHandler::Tool_GetView(FPD_Document pDocument, FS_HWND hParent)
{
    CXbrlModelPanelView* pView = NULL;
    int count = m_PanelViewArray.size();
    for(int i = 0; i < count; i ++)
    {
        CXbrlModelPanelView* XbrlModelPanelView = m_PanelViewArray.at(i);
        if( XbrlModelPanelView->GetPDFDoc() == pDocument && XbrlModelPanelView->GetParentWnd()  == hParent)
        {
            pView = XbrlModelPanelView;
            break;
        }
    }
    return pView;
}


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
#include "xbrlmodelpanelview.h"

CXbrlModelPanelView::CXbrlModelPanelView(FPD_Document pPDFDoc)
{
    m_pPDFDoc = pPDFDoc;
    m_pXbrlModelPanel = nullptr;
    m_hOwner = NULL;
    m_bFirstActive = FALSE;
}

FS_HWND CXbrlModelPanelView::GetHwnd()
{
    if(nullptr == m_pXbrlModelPanel)
    {
        this->Create(m_hOwner);
    }

    FS_BOOL bResult = IsWindow(m_pXbrlModelPanel->GetSafeHwnd());
    if (!bResult)
    {
        return NULL;
    }
    return m_pXbrlModelPanel->GetSafeHwnd();
}

void CXbrlModelPanelView::OnPanelActive()
{
    if (FALSE == m_bFirstActive)
    {
        ASSERT(m_hOwner);
        if(nullptr == m_pXbrlModelPanel)
        {
            this->Create(m_hOwner);
        }
        m_bFirstActive = TRUE;
    }
}

void CXbrlModelPanelView::Init(FPD_Document pDoc, FS_HWND hParent)
{
    if(!pDoc)
        return;
    m_pPDFDoc = pDoc;
    m_hOwner = hParent;
}

FS_BOOL CXbrlModelPanelView::Create(FS_HWND hParent)
{
    if(!m_pPDFDoc) return FALSE;
    int nCount = FRAppCountDocsOfPDDoc();
    FR_Document pTempDoc = NULL;
    for(int i = 0; i < nCount; i++)
    {
        pTempDoc = FRAppGetDocOfPDDoc(i);
        if(FRDocGetPDDoc(pTempDoc) == m_pPDFDoc)
        {
            break;
        }
    }
    if(!pTempDoc)
    {
        return FALSE;
    }

    m_pXbrlModelPanel = new CNavPage(FRAppGetActiveDocOfPDDoc());
    if (!m_pXbrlModelPanel->Create(NULL,
        L"XBRL Editor",
        FWS_ADDTOTITLE | WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        CRect(0, 0, 500, 500), CWnd::FromHandle(hParent),
        ID_PAGE))
    {
        delete m_pXbrlModelPanel;
        m_pXbrlModelPanel = NULL;
        return FALSE;
    }


    m_hOwner = hParent;
    return TRUE;
}

FPD_Document CXbrlModelPanelView::GetPDFDoc()
{
    return m_pPDFDoc;
}

FS_HWND CXbrlModelPanelView::GetParentWnd()
{
    return m_hOwner;
}

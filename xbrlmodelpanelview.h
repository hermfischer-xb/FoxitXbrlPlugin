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

#ifndef XBRLMODELPANELVIEW_H
#define XBRLMODELPANELVIEW_H

#include "StdAfx.h"
#include "NavPage.h"

class CXbrlModelPanelView
{
public:
    CXbrlModelPanelView(FPD_Document pPDFDoc);

public:
    FS_HWND                 GetHwnd();
    void                    OnPanelActive();

    void                    Init(FPD_Document pDoc,FS_HWND hParent);
    FS_BOOL                 Create(FS_HWND hParent);

    FPD_Document            GetPDFDoc();
    FS_HWND                 GetParentWnd();
    CNavPage*               GetXbrlModelPanel(){return m_pXbrlModelPanel;}
    void                    StParentWnd(FS_HWND hParent){m_hOwner = hParent;}
    FS_BOOL                 GetIsFirstActive(){return m_bFirstActive;}

protected:
    CNavPage*                   m_pXbrlModelPanel;
    FPD_Document				m_pPDFDoc;
    FS_HWND						m_hOwner;
    FS_BOOL						m_bFirstActive;
};

#endif // XBRLMODELPANELVIEW_H

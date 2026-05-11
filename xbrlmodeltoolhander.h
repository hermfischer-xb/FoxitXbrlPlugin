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

#ifndef XBRLMODELTOOLHANDLER_H
#define XBRLMODELTOOLHANDLER_H

#include <vector>
using namespace std;

#include "xbrlmodelpanelview.h"

class CXbrlModelToolHandler
{
public:
    CXbrlModelToolHandler();
    ~CXbrlModelToolHandler();

   static FS_LPSTR              Tool_GetName(FS_LPVOID clientData);
   static FS_LPCWSTR            Tool_GetTitle(FS_LPVOID clientData);
   static void                  Tool_InitNewView(FS_LPVOID clientData, FPD_Document pDocument, FS_HWND hParent);
   static void                  Tool_CloseView(FS_LPVOID clientData, FS_HWND window, FPD_Document doc);
   static void                  Tool_SetActiveView(FS_LPVOID clientData, FPD_Document doc, FS_HWND window);
   static void                  Tool_GetButtonTip(FS_LPVOID clientData, FS_WideString* csOutTip);
   static FS_DIBitmap           Tool_PanelViewGetButtonIconUnion(FS_LPVOID clientData,FS_APPMODE mode,FS_BTNSTATE state, FS_ICONSIZE size);
   static FS_HWND               Tool_PanelViewOnGetHwnd(FS_LPVOID clientData, FPD_Document doc, FS_HWND parent);
   static FS_HWND               Tool_PanelViewOnPanelActive(FS_LPVOID clientData, FPD_Document doc, FS_HWND parent);

   static CXbrlModelPanelView*     Tool_GetView(FPD_Document pDocument, FS_HWND hParent);

   static FS_DIBitmap      m_pPanelIcon;

   static std::vector<CXbrlModelPanelView*> m_PanelViewArray;
};

#endif // XBRLMODELTOOLHANDLER_H

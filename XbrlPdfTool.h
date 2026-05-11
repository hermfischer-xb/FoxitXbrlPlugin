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

#ifndef XBRL_PDF_TOOL_H
#define XBRL_PDF_TOOL_H

#define XBRL_PDF_TOOL_NAME "XbrlModelHighlight"

class CNavPage;

class XbrlPdfTool
{
public:
    static void Register();
    static void Activate();
    static void Deactivate();
    static bool IsActive();
    static FR_Tool GetTool();

    // Force a redraw of all docs that have an XBRL panel attached.
    static void InvalidateAll();

    // Tool-callback implementations.
    static FS_BOOL OnInit(FS_LPVOID clientData);
    static FS_BOOL OnDestroy(FS_LPVOID clientData);
    static void    OnActivate(FS_LPVOID clientData, FS_BOOL bPersistent);
    static void    OnDeactivate(FS_LPVOID clientData);
    static FS_BOOL OnLButtonDown(FS_LPVOID clientData, FR_PageView pageview, FS_UINT nFlags, FS_DevicePoint point);
    static FS_BOOL OnLButtonUp(FS_LPVOID clientData, FR_PageView pageview, FS_UINT nFlags, FS_DevicePoint point);
    static FS_BOOL OnMouseMove(FS_LPVOID clientData, FR_PageView pageview, FS_UINT nFlags, FS_DevicePoint point);
    static FS_BOOL IsEnabled(FS_LPVOID clientData);
    static FS_BOOL OnDraw(FS_LPVOID clientData, FR_WinPort winPort, FS_DWORD dwFlags);
    static FS_BOOL IsProcessing(FS_LPVOID clientData);
    static FS_BOOL IsWndCapturing(FS_LPVOID clientData);
};

#endif

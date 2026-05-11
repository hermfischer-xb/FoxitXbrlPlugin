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

#ifndef XBRLMODEL_OPERATION_H
#define XBRLMODEL_OPERATION_H

#include "stdafx.h"

#define SAMPLE_XBRLMODEL_USERMSG_SHOWBOOKMARK (WM_USER+100)
#define SAMPLE_XBRLMODEL_USERMSG_DELETEBOOKMARK (WM_USER+200)

class XbrlModel_Operation 
{
public:
    XbrlModel_Operation(HWND hNavPage);

    void InitPdfDoc(FR_Document pDoc);
    FPD_Bookmark InitDocRootBookmark();
    void DestroyBookmark(FPD_Bookmark hBookmark);
    FPD_Bookmark AddChildBookmark(FPD_Bookmark hParent, FS_LPCSTR csTitle);
    FPD_Bookmark AddSiblingBookmark(FPD_Bookmark hPreBookmark, FS_LPCSTR csTitle);
    FPD_Bookmark FindBookmark(FPD_Bookmark hParent, FS_LPCSTR csTitle);
    void GotoBookmarkDest(FPD_Bookmark hBookmark);

    void DeleteBookmark(FPD_Bookmark hDeleteBookmark);
    void ShowAllChildBookmark(FPD_Bookmark hParent);
    void DeleteBookmarkAndChild(FPD_Bookmark hParent);

    FPD_Object AddNewBookmarkObject(FPD_Object hParentDic, FS_LPCSTR csTitle);
    void AddParentBookmarkCount(FPD_Object hParentDic);
    void DeleteParentBookmarkCount(FPD_Object hParentDic);

private:
	HWND				m_hNavPage;
    FR_Document         m_pDoc;
    FPD_Document        m_pDestDoc;
    FPD_Bookmark        m_pRootBookmark;
};

#endif // XBRLMODEL_OPERATION_H

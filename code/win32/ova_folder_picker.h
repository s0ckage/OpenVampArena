/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef OVA_FOLDER_PICKER_H
#define OVA_FOLDER_PICKER_H
#include <shobjidl.h>
#ifdef _MSC_VER
#pragma comment(lib, "uuid.lib")
#endif

/* The caller owns COM initialisation and the returned UTF-16 path. */
static HRESULT OVA_PickFolder(HWND owner, const wchar_t *title, PWSTR *path) {
    IFileOpenDialog *dialog = NULL;
    IShellItem *computer = NULL, *selected = NULL;
    FILEOPENDIALOGOPTIONS flags = 0;
    HRESULT result = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                      &IID_IFileOpenDialog, (void **)&dialog);
    *path = NULL;
    if (FAILED(result)) return result;
    result = dialog->lpVtbl->GetOptions(dialog, &flags);
    if (SUCCEEDED(result))
        result = dialog->lpVtbl->SetOptions(dialog, flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                                             FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR | FOS_DONTADDTORECENT);
    if (SUCCEEDED(result)) result = dialog->lpVtbl->SetTitle(dialog, title);
    if (SUCCEEDED(result) && SUCCEEDED(SHGetKnownFolderItem(&FOLDERID_ComputerFolder,
            KF_FLAG_DEFAULT, NULL, &IID_IShellItem, (void **)&computer))) {
        dialog->lpVtbl->SetFolder(dialog, computer);
        computer->lpVtbl->Release(computer);
    }
    if (SUCCEEDED(result)) result = dialog->lpVtbl->Show(dialog, owner);
    if (SUCCEEDED(result)) result = dialog->lpVtbl->GetResult(dialog, &selected);
    if (SUCCEEDED(result)) result = selected->lpVtbl->GetDisplayName(selected, SIGDN_FILESYSPATH, path);
    if (selected) selected->lpVtbl->Release(selected);
    dialog->lpVtbl->Release(dialog);
    return result;
}
#endif

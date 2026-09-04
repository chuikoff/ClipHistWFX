// Total Commander File System Plugin Interface 2.1
#pragma once

#include <windows.h>

#define FS_FILE_OK 0
#define FS_FILE_EXISTS 1
#define FS_FILE_NOTFOUND 2
#define FS_FILE_READERROR 3
#define FS_FILE_WRITEERROR 4
#define FS_FILE_USERABORT 5
#define FS_FILE_NOTSUPPORTED 6
#define FS_FILE_EXISTSRESUMEALLOWED 7

#define FS_EXEC_OK 0
#define FS_EXEC_ERROR 1
#define FS_EXEC_YOURSELF -1
#define FS_EXEC_SYMLINK -2

#define FS_COPYFLAGS_OVERWRITE 1
#define FS_COPYFLAGS_RESUME 2
#define FS_COPYFLAGS_MOVE 4

#define RT_Other 0
#define RT_MsgOK 8
#define RT_MsgYesNo 9
#define RT_MsgOKCancel 10

#define MSGTYPE_DETAILS 3
#define MSGTYPE_IMPORTANTERROR 6
#define MSGTYPE_OPERATIONCOMPLETE 7

#define FS_STATUS_START 0
#define FS_STATUS_END 1
#define FS_STATUS_OP_LIST 1
#define FS_STATUS_OP_GET_SINGLE 2
#define FS_STATUS_OP_PUT_SINGLE 4
#define FS_STATUS_OP_DELETE 8
#define FS_STATUS_OP_EXEC 11

#define FS_BITMAP_NONE 0
#define FS_BITMAP_EXTRACTED 1
#define FS_BITMAP_EXTRACT_YOURSELF 2
#define FS_BITMAP_EXTRACT_YOURSELF_ANDDELETE 3
#define FS_BITMAP_CACHE 256

typedef struct {
    DWORD SizeLow, SizeHigh;
    FILETIME LastWriteTime;
    int Attr;
} RemoteInfoStruct;

typedef int(__stdcall* tProgressProc)(int PluginNr, char* SourceName, char* TargetName, int PercentDone);
typedef void(__stdcall* tLogProc)(int PluginNr, int MsgType, char* LogString);
typedef BOOL(__stdcall* tRequestProc)(int PluginNr, int RequestType, char* CustomTitle,
    char* CustomText, char* ReturnedText, int maxlen);

typedef int(__stdcall* tProgressProcW)(int PluginNr, WCHAR* SourceName, WCHAR* TargetName, int PercentDone);
typedef void(__stdcall* tLogProcW)(int PluginNr, int MsgType, WCHAR* LogString);
typedef BOOL(__stdcall* tRequestProcW)(int PluginNr, int RequestType, WCHAR* CustomTitle,
    WCHAR* CustomText, WCHAR* ReturnedText, int maxlen);

typedef struct {
    DWORD Size;
    DWORD PluginInterfaceVersionLow;
    DWORD PluginInterfaceVersionHi;
    char DefaultIniName[MAX_PATH];
} FsDefaultParamStruct;

#define ft_nomorefields 0
#define ft_numeric_32 1
#define ft_numeric_64 2
#define ft_string 8
#define ft_stringw 11
#define ft_datetime 10
#define ft_nosuchfield -1
#define ft_fieldempty -3
#define CONTENT_DELAYIFSLOW 1

# Quiet for Windows

The Windows build uses Win32 + WebView2 (Chromium), so pages can differ slightly
from the Linux WebKit build. The release zip contains `quiet.exe`,
`WebView2Loader.dll`, and `quiet.ico`; keep all three together.

Windows 11 includes the WebView2 runtime. On Windows 10, install the
[WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)
if Quiet says it is missing.

## Build from source

Needs Visual Studio Build Tools with the C++ workload, Windows 10/11 SDK, and
the `Microsoft.Web.WebView2` NuGet package. From a Developer Command Prompt:

```
nuget install Microsoft.Web.WebView2 -OutputDirectory ..\webview2 -ExcludeVersion
set WV2=%CD%\..\webview2\Microsoft.Web.WebView2\build\native
build.bat
```

CI builds the same source on `windows-latest` and attaches the zip to the
release.

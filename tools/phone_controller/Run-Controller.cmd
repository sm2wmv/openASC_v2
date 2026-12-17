@echo off
setlocal
rem Prefer a private runtime so PowerShell does not need Node.js on PATH.
set "OPENASC_PHONE_NODE=%~dp0.runtime\node.exe"
if exist "%OPENASC_PHONE_NODE%" goto runtime_found
set "OPENASC_PHONE_NODE="
for %%N in (node.exe) do set "OPENASC_PHONE_NODE=%%~$PATH:N"
if defined OPENASC_PHONE_NODE goto runtime_found
set "OPENASC_PHONE_NODE=%ProgramFiles%\nodejs\node.exe"
if exist "%OPENASC_PHONE_NODE%" goto runtime_found
set "OPENASC_PHONE_NODE=%LocalAppData%\Programs\nodejs\node.exe"
if exist "%OPENASC_PHONE_NODE%" goto runtime_found
echo Node.js 22 or newer was not found.
echo Install it from https://nodejs.org/ or put a portable Windows runtime in:
echo %~dp0.runtime
exit /b 1

:runtime_found
"%OPENASC_PHONE_NODE%" -e "if(Number(process.versions.node.split('.')[0]) < 22) { console.error('openASC needs Node.js 22 or newer.'); process.exit(1); }"
if errorlevel 1 exit /b 1
pushd "%~dp0"
if errorlevel 1 exit /b 1
if "%~1"=="" (
  "%OPENASC_PHONE_NODE%" server.mjs --help
) else (
  "%OPENASC_PHONE_NODE%" server.mjs %*
)
set "OPENASC_PHONE_EXIT=%ERRORLEVEL%"
popd
exit /b %OPENASC_PHONE_EXIT%

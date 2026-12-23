@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
cl /nologo /std:c++20 /EHsc /MD /O2 /DIMGUI_ENABLE_STB_TRUETYPE /I ig main.cpp ig\imgui.cpp ig\imgui_draw.cpp ig\imgui_tables.cpp ig\imgui_widgets.cpp /Fe:hud_test.exe

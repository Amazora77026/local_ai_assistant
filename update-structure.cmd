@echo off
cd /d "%~dp0"
(
echo === PROJECT STRUCTURE ===
echo Generated: %DATE% %TIME%
echo.
echo === TRACKED FILES (git ls-files) ===
git ls-files
echo.
echo === TOP-LEVEL ===
dir /b /ad
echo.
echo === SRC ===
if exist src (tree /F /A src) else (echo src/ not created yet)
echo.
echo === CONFIG ===
if exist config (tree /F /A config) else (echo config/ not created yet)
echo.
echo === CMAKE ===
if exist cmake (tree /F /A cmake) else (echo cmake/ not created yet)
) > STRUCTURE.txt
echo STRUCTURE.txt updated.
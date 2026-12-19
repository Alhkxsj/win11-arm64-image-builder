@echo off
pnputil /add-driver C:\xnj\vioinput.inf /install >C:\xnj\install.log 2>&1
echo RESULT=%errorlevel% >>C:\xnj\install.log
pnputil /scan-devices >>C:\xnj\install.log 2>&1
exit /b 0

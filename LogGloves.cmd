@echo off
python "%~dp0tools\glove_logger.py" %*
if errorlevel 1 pause

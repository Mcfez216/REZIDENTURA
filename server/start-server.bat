@echo off
rem Starts the Rezidentura world server on this Windows PC. Keep this window open while people play.
rem Players connect to this PC's address (or your public address, with port 7468 forwarded on the router).
cd /d "%~dp0"
if not exist data mkdir data
rezserver.exe --port 7468 --data data --city london --name "Rezidentura"
pause

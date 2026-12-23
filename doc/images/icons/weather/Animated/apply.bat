@echo off
rem Applies this icon set to a weather plugin.
rem Usage: apply.bat [OpenWeatherPlugin or OpenMeteoPlugin], default is OpenWeatherPlugin.
python "%~dp0..\apply_weather_icons.py" "%~dp0." %*

@echo off
call "%HTTP_TEST_VCVARS%" >nul
if errorlevel 1 exit /b %ERRORLEVEL%

pushd "%HTTP_TEST_OUT%"
cl.exe /nologo /EHsc /MT /DWIN32 /D_DEBUG /DCURL_STATICLIB /I "%HTTP_TEST_REPO%\Pub\Include" /I "%HTTP_TEST_REPO%\GameCommon\HTTP" /FeHTTPFetchTlsProbe.exe "%HTTP_TEST_REPO%\Tests\HTTPTests\HTTPFetchTlsProbe.cpp" "%HTTP_TEST_REPO%\GameCommon\HTTP\HTTP.cpp" "%HTTP_TEST_REPO%\GameCommon\HTTP\HTTPFetchCurl.cpp" /link /LIBPATH:"%HTTP_TEST_REPO%\Pub\Libs" libcurl.lib libssl.lib libcrypto.lib zlib.lib ws2_32.lib wldap32.lib crypt32.lib advapi32.lib normaliz.lib bcrypt.lib secur32.lib user32.lib
set BUILD_RESULT=%ERRORLEVEL%
popd
exit /b %BUILD_RESULT%

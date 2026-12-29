// rec_http.h -- the recovery web page. It installs a BIOS or EOS Lite.
#pragma once

void Http_Start(void);
void Http_Stop(void);
void Http_Poll(void);           // once per frame. An install runs inside this call.
int  Http_IsUp(void);
int  Http_Receiving(void);      // percent of an upload, or -1

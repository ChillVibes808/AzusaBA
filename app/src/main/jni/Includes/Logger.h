//
//  Logger.h
//
//  Created by MJ (Ruit) on 1/1/19.
//

#ifndef Logger_h
#define Logger_h

#include <jni.h>
#include <android/log.h>

#include "Includes/obfuscate.h"

enum LogType {
    oDEBUG = 3,
    oERROR = 6,
    oINFO  = 4,
    oWARN  = 5
};

#define TAG OBFUSCATE("NEKO")

#define LOGD(fmt, ...) ((void)__android_log_print(oDEBUG, TAG, OBFUSCATE(fmt), ##__VA_ARGS__))
 #define LOGE(fmt, ...) ((void)__android_log_print(oERROR, TAG, OBFUSCATE(fmt), ##__VA_ARGS__))
 #define LOGI(fmt, ...) ((void)__android_log_print(oINFO,  TAG, OBFUSCATE(fmt), ##__VA_ARGS__))
 #define LOGW(fmt, ...) ((void)__android_log_print(oWARN,  TAG, OBFUSCATE(fmt), ##__VA_ARGS__))
#endif /* Logger_h */

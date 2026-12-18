#include "fast/renderer3ds/mobile_resource_signals.h"
#include <jni.h>

extern "C" JNIEXPORT void JNICALL
Java_org_triaevum_android_AndroidResourceMonitor_setThermalLimited(JNIEnv*, jclass, jboolean limited) {
    Fast::Renderer3ds::MobileSignals.SetThermalLimited(limited == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL
Java_org_triaevum_android_AndroidResourceMonitor_requestTrim(JNIEnv*, jclass) {
    Fast::Renderer3ds::MobileSignals.RequestTrim();
}

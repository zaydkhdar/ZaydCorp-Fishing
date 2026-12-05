LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := ZaydCorpFishing
LOCAL_SRC_FILES := main.cpp
LOCAL_LDLIBS := -llog -ldl -landroid
LOCAL_CPPFLAGS := -std=c++17 -fvisibility=default
# Tell the compiler to look in the jni folder for headers
LOCAL_C_INCLUDES := $(LOCAL_PATH)
include $(BUILD_SHARED_LIBRARY)

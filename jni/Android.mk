LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := ZaydCorpFishing
LOCAL_SRC_FILES := main.cpp
LOCAL_LDLIBS := -llog -ldl -landroid
LOCAL_CPPFLAGS := -std=c++17 -fvisibility=default
include $(BUILD_SHARED_LIBRARY)

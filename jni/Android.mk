LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := ZaydCorpFishing
LOCAL_SRC_FILES := main.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH)
LOCAL_CPPFLAGS := -std=c++17 -fvisibility=default
LOCAL_LDLIBS := -llog -ldl -landroid
# THIS IS THE MAGIC LINE 👇
LOCAL_LDFLAGS := -Wl,--unresolved-symbols=ignore-all
include $(BUILD_SHARED_LIBRARY)

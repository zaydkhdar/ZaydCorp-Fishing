
LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := MansionEscape

LOCAL_SRC_FILES := \
    main.cpp \
    ../aml-source/mod/logger.cpp

LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/../include \
    $(LOCAL_PATH)/../aml-source/include

LOCAL_CPPFLAGS += -std=c++17
LOCAL_LDLIBS := -llog

include $(BUILD_SHARED_LIBRARY)

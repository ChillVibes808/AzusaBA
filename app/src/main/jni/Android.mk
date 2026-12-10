LOCAL_PATH := $(call my-dir)


include $(CLEAR_VARS)
LOCAL_MODULE            := libdobby
LOCAL_SRC_FILES         := libs/libraries/$(TARGET_ARCH_ABI)/libdobby.a
LOCAL_EXPORT_C_INCLUDES := $(LOCAL_PATH)/dobby/
include $(PREBUILT_STATIC_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE            := libfmt
LOCAL_SRC_FILES         := libs/libraries/$(TARGET_ARCH_ABI)/libfmt.a
LOCAL_EXPORT_C_INCLUDES := $(LOCAL_PATH)/includes
include $(PREBUILT_STATIC_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE            := libkeystone
LOCAL_SRC_FILES         := libs/libraries/$(TARGET_ARCH_ABI)/libkeystone.a
LOCAL_EXPORT_C_INCLUDES := $(LOCAL_PATH)/includes
include $(PREBUILT_STATIC_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libNeko

#LOCAL_CFLAGS :=  -std=c23
LOCAL_CPPFLAGS := -std=c++17
LOCAL_CPPFLAGS += -Wno-error=format-security -fpermissive -w -Werror
LOCAL_CPPFLAGS += -fno-rtti -fno-exceptions -fms-extensions -Wno-error=c++11-narrowing -fvisibility=hidden
LOCAL_CPPFLAGS += -fexceptions

LOCAL_STATIC_LIBRARIES := libdobby libfmt libkeystone

LOCAL_C_INCLUDES += $(LOCAL_PATH)
LOCAL_C_INCLUDES += $(LOCAL_PATH)/Includes
LOCAL_C_INCLUDES += $(LOCAL_PATH)/il2cppApi
LOCAL_C_INCLUDES += $(LOCAL_PATH)/include
LOCAL_C_INCLUDES += $(LOCAL_PATH)/Game
LOCAL_C_INCLUDES += $(LOCAL_PATH)/Tools
LOCAL_C_INCLUDES += $(LOCAL_PATH)/ImGui
LOCAL_C_INCLUDES += $(LOCAL_PATH)/ImGui/backends

LOCAL_SRC_FILES := main.cpp
LOCAL_SRC_FILES += il2cppApi/il2cpp_boot.cpp
LOCAL_SRC_FILES += il2cppApi/il2cpp-api-functions.cpp
LOCAL_SRC_FILES += ImGui/imgui.cpp
LOCAL_SRC_FILES += ImGui/imgui_demo.cpp
LOCAL_SRC_FILES += ImGui/imgui_draw.cpp
LOCAL_SRC_FILES += ImGui/imgui_tables.cpp
LOCAL_SRC_FILES += ImGui/imgui_widgets.cpp
LOCAL_SRC_FILES += ImGui/backends/imgui_impl_android.cpp
LOCAL_SRC_FILES += ImGui/backends/imgui_impl_opengl3.cpp
LOCAL_SRC_FILES += ImGui/my_imgui.cpp
LOCAL_SRC_FILES += il2cppApi/xdl/xdl.c
LOCAL_SRC_FILES += il2cppApi/xdl/xdl_iterate.c
LOCAL_SRC_FILES += il2cppApi/xdl/xdl_linker.c
LOCAL_SRC_FILES += il2cppApi/xdl/xdl_lzma.c
LOCAL_SRC_FILES += il2cppApi/xdl/xdl_util.c
LOCAL_SRC_FILES += Tools/Tools.cpp
LOCAL_SRC_FILES += Tools/HookUtils.cpp
LOCAL_SRC_FILES += Tools/PtrHook.cpp
LOCAL_SRC_FILES += Game/Config.cpp


#LOCAL_CPPFLAGS += -mllvm -sobf -mllvm -split -mllvm -bcf -mllvm -bcf_loop=1 -mllvm -bcf_prob=5 -mllvm -fla 
    
    
LOCAL_LDLIBS := -llog -landroid -lEGL -lGLESv3

include $(BUILD_SHARED_LIBRARY) #文件

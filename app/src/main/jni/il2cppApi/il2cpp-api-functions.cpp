#pragma once
#include <stdio.h>
#include <android/log.h>
#include <dlfcn.h>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <inttypes.h>
#include <codecvt>
#include <locale>
#include "xdl/xdl.h"
#include "il2cpp-class.h"
#include "Includes/Logger.h"
#include "Includes/obfuscate.h"
#include "il2cpp-api-functions.h"
extern uint64_t il2cpp_base;
#define DO_API(r, n, p)                           \
	{                                             \
		n = (r(*) p)xdl_sym(handle, #n, nullptr); \
		if (!n)                                   \
		{                                         \
			LOGW("api not found %s", #n);         \
		}                                         \
	}

#ifndef DO_API_NO_RETURN
#define DO_API_NO_RETURN(r, n, p) DO_API(r, n, p)
#endif

using namespace std;
static std::map<std::string, uintptr_t> Fields;
static std::map<std::string, uintptr_t> Methods;

int (*il2cpp_init)(const char *domain_name) = nullptr;
int (*il2cpp_init_utf16)(const Il2CppChar *domain_name) = nullptr;
void (*il2cpp_shutdown)() = nullptr;
void (*il2cpp_set_config_dir)(const char *config_path) = nullptr;
void (*il2cpp_set_data_dir)(const char *data_path) = nullptr;
void (*il2cpp_set_temp_dir)(const char *temp_path) = nullptr;
void (*il2cpp_set_commandline_arguments)(int argc, const char *const argv[], const char *basedir) = nullptr;
void (*il2cpp_set_commandline_arguments_utf16)(int argc, const Il2CppChar *const argv[], const char *basedir) = nullptr;
void (*il2cpp_set_config_utf16)(const Il2CppChar *executablePath) = nullptr;
void (*il2cpp_set_config)(const char *executablePath) = nullptr;
void (*il2cpp_set_memory_callbacks)(Il2CppMemoryCallbacks *callbacks) = nullptr;
const Il2CppImage *(*il2cpp_get_corlib)() = nullptr;
void (*il2cpp_add_internal_call)(const char *name, Il2CppMethodPointer method) = nullptr;
Il2CppMethodPointer (*il2cpp_resolve_icall)(const char *name) = nullptr;
void *(*il2cpp_alloc)(size_t size) = nullptr;
void (*il2cpp_free)(void *ptr) = nullptr;
Il2CppClass *(*il2cpp_array_class_get)(Il2CppClass *element_class, uint32_t rank) = nullptr;
uint32_t (*il2cpp_array_length)(Il2CppArray *array) = nullptr;
uint32_t (*il2cpp_array_get_byte_length)(Il2CppArray *array) = nullptr;
Il2CppArray *(*il2cpp_array_new)(Il2CppClass *elementTypeInfo, il2cpp_array_size_t length) = nullptr;
Il2CppArray *(*il2cpp_array_new_specific)(Il2CppClass *arrayTypeInfo, il2cpp_array_size_t length) = nullptr;
Il2CppArray *(*il2cpp_array_new_full)(Il2CppClass *array_class, il2cpp_array_size_t *lengths, il2cpp_array_size_t *lower_bounds) = nullptr;
Il2CppClass *(*il2cpp_bounded_array_class_get)(Il2CppClass *element_class, uint32_t rank, bool bounded) = nullptr;
int (*il2cpp_array_element_size)(const Il2CppClass *array_class) = nullptr;
const Il2CppImage *(*il2cpp_assembly_get_image)(const Il2CppAssembly *assembly) = nullptr;
void (*il2cpp_class_for_each)(void (*klassReportFunc)(Il2CppClass *klass, void *userData), void *userData) = nullptr;
const Il2CppType *(*il2cpp_class_enum_basetype)(Il2CppClass *klass) = nullptr;
bool (*il2cpp_class_is_generic)(const Il2CppClass *klass) = nullptr;
bool (*il2cpp_class_is_inflated)(const Il2CppClass *klass) = nullptr;
bool (*il2cpp_class_is_assignable_from)(Il2CppClass *klass, Il2CppClass *oklass) = nullptr;
bool (*il2cpp_class_is_subclass_of)(Il2CppClass *klass, Il2CppClass *klassc, bool check_interfaces) = nullptr;
bool (*il2cpp_class_has_parent)(Il2CppClass *klass, Il2CppClass *klassc) = nullptr;
Il2CppClass *(*il2cpp_class_from_il2cpp_type)(const Il2CppType *type) = nullptr;
Il2CppClass *(*il2cpp_class_from_name)(const Il2CppImage *image, const char *namespaze, const char *name) = nullptr;
Il2CppClass *(*il2cpp_class_from_system_type)(Il2CppReflectionType *type) = nullptr;
Il2CppClass *(*il2cpp_class_get_element_class)(Il2CppClass *klass) = nullptr;
const EventInfo *(*il2cpp_class_get_events)(Il2CppClass *klass, void **iter) = nullptr;
FieldInfo *(*il2cpp_class_get_fields)(Il2CppClass *klass, void **iter) = nullptr;
Il2CppClass *(*il2cpp_class_get_nested_types)(Il2CppClass *klass, void **iter) = nullptr;
Il2CppClass *(*il2cpp_class_get_interfaces)(Il2CppClass *klass, void **iter) = nullptr;
const PropertyInfo *(*il2cpp_class_get_properties)(Il2CppClass *klass, void **iter) = nullptr;
const PropertyInfo *(*il2cpp_class_get_property_from_name)(Il2CppClass *klass, const char *name) = nullptr;
FieldInfo *(*il2cpp_class_get_field_from_name)(Il2CppClass *klass, const char *name) = nullptr;
const MethodInfo *(*il2cpp_class_get_methods)(Il2CppClass *klass, void **iter) = nullptr;
const MethodInfo *(*il2cpp_class_get_method_from_name)(Il2CppClass *klass, const char *name, int argsCount) = nullptr;
const char *(*il2cpp_class_get_name)(Il2CppClass *klass) = nullptr;
void (*il2cpp_type_get_name_chunked)(const Il2CppType *type, void (*chunkReportFunc)(void *data, void *userData), void *userData) = nullptr;
const char *(*il2cpp_class_get_namespace)(Il2CppClass *klass) = nullptr;
Il2CppClass *(*il2cpp_class_get_parent)(Il2CppClass *klass) = nullptr;
Il2CppClass *(*il2cpp_class_get_declaring_type)(Il2CppClass *klass) = nullptr;
int32_t (*il2cpp_class_instance_size)(Il2CppClass *klass) = nullptr;
size_t (*il2cpp_class_num_fields)(const Il2CppClass *enumKlass) = nullptr;
bool (*il2cpp_class_is_valuetype)(const Il2CppClass *klass) = nullptr;
int32_t (*il2cpp_class_value_size)(Il2CppClass *klass, uint32_t *align) = nullptr;
bool (*il2cpp_class_is_blittable)(const Il2CppClass *klass) = nullptr;
int (*il2cpp_class_get_flags)(const Il2CppClass *klass) = nullptr;
bool (*il2cpp_class_is_abstract)(const Il2CppClass *klass) = nullptr;
bool (*il2cpp_class_is_interface)(const Il2CppClass *klass) = nullptr;
int (*il2cpp_class_array_element_size)(const Il2CppClass *klass) = nullptr;
Il2CppClass *(*il2cpp_class_from_type)(const Il2CppType *type) = nullptr;
const Il2CppType *(*il2cpp_class_get_type)(Il2CppClass *klass) = nullptr;
uint32_t (*il2cpp_class_get_type_token)(Il2CppClass *klass) = nullptr;
bool (*il2cpp_class_has_attribute)(Il2CppClass *klass, Il2CppClass *attr_class) = nullptr;
bool (*il2cpp_class_has_references)(Il2CppClass *klass) = nullptr;
bool (*il2cpp_class_is_enum)(const Il2CppClass *klass) = nullptr;
const Il2CppImage *(*il2cpp_class_get_image)(Il2CppClass *klass) = nullptr;
const char *(*il2cpp_class_get_assemblyname)(const Il2CppClass *klass) = nullptr;
int (*il2cpp_class_get_rank)(const Il2CppClass *klass) = nullptr;
uint32_t (*il2cpp_class_get_data_size)(const Il2CppClass *klass) = nullptr;
void *(*il2cpp_class_get_static_field_data)(const Il2CppClass *klass) = nullptr;
size_t (*il2cpp_class_get_bitmap_size)(const Il2CppClass *klass) = nullptr;
void (*il2cpp_class_get_bitmap)(Il2CppClass *klass, size_t *bitmap) = nullptr;
bool (*il2cpp_stats_dump_to_file)(const char *path) = nullptr;
uint64_t (*il2cpp_stats_get_value)(Il2CppStat stat) = nullptr;
Il2CppDomain *(*il2cpp_domain_get)() = nullptr;
const Il2CppAssembly *(*il2cpp_domain_assembly_open)(Il2CppDomain *domain, const char *name) = nullptr;
const Il2CppAssembly **(*il2cpp_domain_get_assemblies)(const Il2CppDomain *domain, size_t *size) = nullptr;
void (*il2cpp_raise_exception)(Il2CppException *) = nullptr;
Il2CppException *(*il2cpp_exception_from_name_msg)(const Il2CppImage *image, const char *name_space, const char *name, const char *msg) = nullptr;
Il2CppException *(*il2cpp_get_exception_argument_null)(const char *arg) = nullptr;
void (*il2cpp_format_exception)(const Il2CppException *ex, char *message, int message_size) = nullptr;
void (*il2cpp_format_stack_trace)(const Il2CppException *ex, char *output, int output_size) = nullptr;
void (*il2cpp_unhandled_exception)(Il2CppException *) = nullptr;
void (*il2cpp_native_stack_trace)(const Il2CppException *ex, uintptr_t **addresses, int *numFrames, char **imageUUID, char **imageName) = nullptr;
int (*il2cpp_field_get_flags)(FieldInfo *field) = nullptr;
const char *(*il2cpp_field_get_name)(FieldInfo *field) = nullptr;
Il2CppClass *(*il2cpp_field_get_parent)(FieldInfo *field) = nullptr;
size_t (*il2cpp_field_get_offset)(FieldInfo *field) = nullptr;
const Il2CppType *(*il2cpp_field_get_type)(FieldInfo *field) = nullptr;
void (*il2cpp_field_get_value)(Il2CppObject *obj, FieldInfo *field, void *value) = nullptr;
Il2CppObject *(*il2cpp_field_get_value_object)(FieldInfo *field, Il2CppObject *obj) = nullptr;
bool (*il2cpp_field_has_attribute)(FieldInfo *field, Il2CppClass *attr_class) = nullptr;
void (*il2cpp_field_set_value)(Il2CppObject *obj, FieldInfo *field, void *value) = nullptr;
void (*il2cpp_field_static_get_value)(FieldInfo *field, void *value) = nullptr;
void (*il2cpp_field_static_set_value)(FieldInfo *field, void *value) = nullptr;
void (*il2cpp_field_set_value_object)(Il2CppObject *instance, FieldInfo *field, Il2CppObject *value) = nullptr;
bool (*il2cpp_field_is_literal)(FieldInfo *field) = nullptr;
void (*il2cpp_gc_collect)(int maxGenerations) = nullptr;
int32_t (*il2cpp_gc_collect_a_little)() = nullptr;
void (*il2cpp_gc_start_incremental_collection)() = nullptr;
void (*il2cpp_gc_disable)() = nullptr;
void (*il2cpp_gc_enable)() = nullptr;
bool (*il2cpp_gc_is_disabled)() = nullptr;
void (*il2cpp_gc_set_mode)(Il2CppGCMode mode) = nullptr;
int64_t (*il2cpp_gc_get_max_time_slice_ns)() = nullptr;
void (*il2cpp_gc_set_max_time_slice_ns)(int64_t maxTimeSlice) = nullptr;
bool (*il2cpp_gc_is_incremental)() = nullptr;
int64_t (*il2cpp_gc_get_used_size)() = nullptr;
int64_t (*il2cpp_gc_get_heap_size)() = nullptr;
void (*il2cpp_gc_wbarrier_set_field)(Il2CppObject *obj, void **targetAddress, void *object) = nullptr;
bool (*il2cpp_gc_has_strict_wbarriers)() = nullptr;
void (*il2cpp_gc_set_external_allocation_tracker)(void (*func)(void *, size_t, int)) = nullptr;
void (*il2cpp_gc_set_external_wbarrier_tracker)(void (*func)(void **)) = nullptr;
void (*il2cpp_gc_foreach_heap)(void (*func)(void *data, void *userData), void *userData) = nullptr;
void (*il2cpp_stop_gc_world)() = nullptr;
void (*il2cpp_start_gc_world)() = nullptr;
void *(*il2cpp_gc_alloc_fixed)(size_t size) = nullptr;
void (*il2cpp_gc_free_fixed)(void *address) = nullptr;
uint32_t (*il2cpp_gchandle_new)(Il2CppObject *obj, bool pinned) = nullptr;
uint32_t (*il2cpp_gchandle_new_weakref)(Il2CppObject *obj, bool track_resurrection) = nullptr;
Il2CppObject *(*il2cpp_gchandle_get_target)(uint32_t gchandle) = nullptr;
void (*il2cpp_gchandle_free)(uint32_t gchandle) = nullptr;
void (*il2cpp_gchandle_foreach_get_target)(void (*func)(void *data, void *userData), void *userData) = nullptr;
uint32_t (*il2cpp_object_header_size)() = nullptr;
uint32_t (*il2cpp_array_object_header_size)() = nullptr;
uint32_t (*il2cpp_offset_of_array_length_in_array_object_header)() = nullptr;
uint32_t (*il2cpp_offset_of_array_bounds_in_array_object_header)() = nullptr;
uint32_t (*il2cpp_allocation_granularity)() = nullptr;
void *(*il2cpp_unity_liveness_allocate_struct)(Il2CppClass *filter, int max_object_count, il2cpp_register_object_callback callback, void *userdata, il2cpp_liveness_reallocate_callback reallocate) = nullptr;
void (*il2cpp_unity_liveness_calculation_from_root)(Il2CppObject *root, void *state) = nullptr;
void (*il2cpp_unity_liveness_calculation_from_statics)(void *state) = nullptr;
void (*il2cpp_unity_liveness_finalize)(void *state) = nullptr;
void (*il2cpp_unity_liveness_free_struct)(void *state) = nullptr;
const Il2CppType *(*il2cpp_method_get_return_type)(const MethodInfo *method) = nullptr;
Il2CppClass *(*il2cpp_method_get_declaring_type)(const MethodInfo *method) = nullptr;
const char *(*il2cpp_method_get_name)(const MethodInfo *method) = nullptr;
const MethodInfo *(*il2cpp_method_get_from_reflection)(const Il2CppReflectionMethod *method) = nullptr;
Il2CppReflectionMethod *(*il2cpp_method_get_object)(const MethodInfo *method, Il2CppClass *refclass) = nullptr;
bool (*il2cpp_method_is_generic)(const MethodInfo *method) = nullptr;
bool (*il2cpp_method_is_inflated)(const MethodInfo *method) = nullptr;
bool (*il2cpp_method_is_instance)(const MethodInfo *method) = nullptr;
uint32_t (*il2cpp_method_get_param_count)(const MethodInfo *method) = nullptr;
const Il2CppType *(*il2cpp_method_get_param)(const MethodInfo *method, uint32_t index) = nullptr;
Il2CppClass *(*il2cpp_method_get_class)(const MethodInfo *method) = nullptr;
bool (*il2cpp_method_has_attribute)(const MethodInfo *method, Il2CppClass *attr_class) = nullptr;
uint32_t (*il2cpp_method_get_flags)(const MethodInfo *method, uint32_t *iflags) = nullptr;
uint32_t (*il2cpp_method_get_token)(const MethodInfo *method) = nullptr;
const char *(*il2cpp_method_get_param_name)(const MethodInfo *method, uint32_t index) = nullptr;
#if IL2CPP_ENABLE_PROFILER
void (*il2cpp_profiler_install)(Il2CppProfiler *prof, Il2CppProfileFunc shutdown_callback) = nullptr;
void (*il2cpp_profiler_set_events)(Il2CppProfileFlags events) = nullptr;
void (*il2cpp_profiler_install_enter_leave)(Il2CppProfileMethodFunc enter, Il2CppProfileMethodFunc fleave) = nullptr;
void (*il2cpp_profiler_install_allocation)(Il2CppProfileAllocFunc callback) = nullptr;
void (*il2cpp_profiler_install_gc)(Il2CppProfileGCFunc callback, Il2CppProfileGCResizeFunc heap_resize_callback) = nullptr;
void (*il2cpp_profiler_install_fileio)(Il2CppProfileFileIOFunc callback) = nullptr;
void (*il2cpp_profiler_install_thread)(Il2CppProfileThreadFunc start, Il2CppProfileThreadFunc end) = nullptr;
#endif
uint32_t (*il2cpp_property_get_flags)(PropertyInfo *prop) = nullptr;
const MethodInfo *(*il2cpp_property_get_get_method)(PropertyInfo *prop) = nullptr;
const MethodInfo *(*il2cpp_property_get_set_method)(PropertyInfo *prop) = nullptr;
const char *(*il2cpp_property_get_name)(PropertyInfo *prop) = nullptr;
Il2CppClass *(*il2cpp_property_get_parent)(PropertyInfo *prop) = nullptr;
Il2CppClass *(*il2cpp_object_get_class)(Il2CppObject *obj) = nullptr;
uint32_t (*il2cpp_object_get_size)(Il2CppObject *obj) = nullptr;
const MethodInfo *(*il2cpp_object_get_virtual_method)(Il2CppObject *obj, const MethodInfo *method) = nullptr;
Il2CppObject *(*il2cpp_object_new)(const Il2CppClass *klass) = nullptr;
void *(*il2cpp_object_unbox)(Il2CppObject *obj) = nullptr;
Il2CppObject *(*il2cpp_value_box)(Il2CppClass *klass, void *data) = nullptr;
void (*il2cpp_monitor_enter)(Il2CppObject *obj) = nullptr;
bool (*il2cpp_monitor_try_enter)(Il2CppObject *obj, uint32_t timeout) = nullptr;
void (*il2cpp_monitor_exit)(Il2CppObject *obj) = nullptr;
void (*il2cpp_monitor_pulse)(Il2CppObject *obj) = nullptr;
void (*il2cpp_monitor_pulse_all)(Il2CppObject *obj) = nullptr;
void (*il2cpp_monitor_wait)(Il2CppObject *obj) = nullptr;
bool (*il2cpp_monitor_try_wait)(Il2CppObject *obj, uint32_t timeout) = nullptr;
Il2CppObject *(*il2cpp_runtime_invoke)(const MethodInfo *method, void *obj, void **params, Il2CppException **exc) = nullptr;
Il2CppObject *(*il2cpp_runtime_invoke_convert_args)(const MethodInfo *method, void *obj, Il2CppObject **params, int paramCount, Il2CppException **exc) = nullptr;
void (*il2cpp_runtime_class_init)(Il2CppClass *klass) = nullptr;
void (*il2cpp_runtime_object_init)(Il2CppObject *obj) = nullptr;
void (*il2cpp_runtime_object_init_exception)(Il2CppObject *obj, Il2CppException **exc) = nullptr;
void (*il2cpp_runtime_unhandled_exception_policy_set)(Il2CppRuntimeUnhandledExceptionPolicy value) = nullptr;
int32_t (*il2cpp_string_length)(Il2CppString *str) = nullptr;
Il2CppChar *(*il2cpp_string_chars)(Il2CppString *str) = nullptr;
Il2CppString *(*il2cpp_string_new)(const char *str) = nullptr;
Il2CppString *(*il2cpp_string_new_len)(const char *str, uint32_t length) = nullptr;
Il2CppString *(*il2cpp_string_new_utf16)(const Il2CppChar *text, int32_t len) = nullptr;
Il2CppString *(*il2cpp_string_new_wrapper)(const char *str) = nullptr;
Il2CppString *(*il2cpp_string_intern)(Il2CppString *str) = nullptr;
Il2CppString *(*il2cpp_string_is_interned)(Il2CppString *str) = nullptr;
Il2CppThread *(*il2cpp_thread_current)() = nullptr;
Il2CppThread *(*il2cpp_thread_attach)(Il2CppDomain *domain) = nullptr;
void (*il2cpp_thread_detach)(Il2CppThread *thread) = nullptr;
Il2CppThread **(*il2cpp_thread_get_all_attached_threads)(size_t *size) = nullptr;
bool (*il2cpp_is_vm_thread)(Il2CppThread *thread) = nullptr;
void (*il2cpp_current_thread_walk_frame_stack)(Il2CppFrameWalkFunc func, void *user_data) = nullptr;
void (*il2cpp_thread_walk_frame_stack)(Il2CppThread *thread, Il2CppFrameWalkFunc func, void *user_data) = nullptr;
bool (*il2cpp_current_thread_get_top_frame)(Il2CppStackFrameInfo *frame) = nullptr;
bool (*il2cpp_thread_get_top_frame)(Il2CppThread *thread, Il2CppStackFrameInfo *frame) = nullptr;
bool (*il2cpp_current_thread_get_frame_at)(int32_t offset, Il2CppStackFrameInfo *frame) = nullptr;
bool (*il2cpp_thread_get_frame_at)(Il2CppThread *thread, int32_t offset, Il2CppStackFrameInfo *frame) = nullptr;
int32_t (*il2cpp_current_thread_get_stack_depth)() = nullptr;
int32_t (*il2cpp_thread_get_stack_depth)(Il2CppThread *thread) = nullptr;
void (*il2cpp_override_stack_backtrace)(Il2CppBacktraceFunc stackBacktraceFunc) = nullptr;
Il2CppObject *(*il2cpp_type_get_object)(const Il2CppType *type) = nullptr;
int (*il2cpp_type_get_type)(const Il2CppType *type) = nullptr;
Il2CppClass *(*il2cpp_type_get_class_or_element_class)(const Il2CppType *type) = nullptr;
char *(*il2cpp_type_get_name)(const Il2CppType *type) = nullptr;
bool (*il2cpp_type_is_byref)(const Il2CppType *type) = nullptr;
uint32_t (*il2cpp_type_get_attrs)(const Il2CppType *type) = nullptr;
bool (*il2cpp_type_equals)(const Il2CppType *type, const Il2CppType *otherType) = nullptr;
char *(*il2cpp_type_get_assembly_qualified_name)(const Il2CppType *type) = nullptr;
bool (*il2cpp_type_is_static)(const Il2CppType *type) = nullptr;
bool (*il2cpp_type_is_pointer_type)(const Il2CppType *type) = nullptr;
const Il2CppAssembly *(*il2cpp_image_get_assembly)(const Il2CppImage *image) = nullptr;
const char *(*il2cpp_image_get_name)(const Il2CppImage *image) = nullptr;
const char *(*il2cpp_image_get_filename)(const Il2CppImage *image) = nullptr;
const MethodInfo *(*il2cpp_image_get_entry_point)(const Il2CppImage *image) = nullptr;
size_t (*il2cpp_image_get_class_count)(const Il2CppImage *image) = nullptr;
const Il2CppClass *(*il2cpp_image_get_class)(const Il2CppImage *image, size_t index) = nullptr;
Il2CppManagedMemorySnapshot *(*il2cpp_capture_memory_snapshot)() = nullptr;
void (*il2cpp_free_captured_memory_snapshot)(Il2CppManagedMemorySnapshot *snapshot) = nullptr;
void (*il2cpp_set_find_plugin_callback)(Il2CppSetFindPlugInCallback method) = nullptr;
void (*il2cpp_register_log_callback)(Il2CppLogCallback method) = nullptr;
void (*il2cpp_debugger_set_agent_options)(const char *options) = nullptr;
bool (*il2cpp_is_debugger_attached)() = nullptr;
void (*il2cpp_register_debugger_agent_transport)(Il2CppDebuggerTransport *debuggerTransport) = nullptr;
bool (*il2cpp_debug_get_method_info)(const MethodInfo *, Il2CppMethodDebugInfo *methodDebugInfo) = nullptr;
void (*il2cpp_unity_install_unitytls_interface)(const void *unitytlsInterfaceStruct) = nullptr;
Il2CppCustomAttrInfo *(*il2cpp_custom_attrs_from_class)(Il2CppClass *klass) = nullptr;
Il2CppCustomAttrInfo *(*il2cpp_custom_attrs_from_method)(const MethodInfo *method) = nullptr;
Il2CppObject *(*il2cpp_custom_attrs_get_attr)(Il2CppCustomAttrInfo *ainfo, Il2CppClass *attr_klass) = nullptr;
bool (*il2cpp_custom_attrs_has_attr)(Il2CppCustomAttrInfo *ainfo, Il2CppClass *attr_klass) = nullptr;
Il2CppArray *(*il2cpp_custom_attrs_construct)(Il2CppCustomAttrInfo *cinfo) = nullptr;
void (*il2cpp_custom_attrs_free)(Il2CppCustomAttrInfo *ainfo) = nullptr;
void (*il2cpp_class_set_userdata)(Il2CppClass *klass, void *userdata) = nullptr;
int (*il2cpp_class_get_userdata_offset)() = nullptr;
void (*il2cpp_set_default_thread_affinity)(int64_t affinity_mask) = nullptr;

__always_inline int il2cpp_api_init()
{
	void *handle = xdl_open("libil2cpp.so", 0);
	if (handle)
	{
		LOGI("il2cpp_handle: %p", handle);
		DO_API(int, il2cpp_init, (const char *domain_name));
		DO_API(int, il2cpp_init_utf16, (const Il2CppChar *domain_name));
		DO_API(void, il2cpp_shutdown, ());
		DO_API(void, il2cpp_set_config_dir, (const char *config_path));
		DO_API(void, il2cpp_set_data_dir, (const char *data_path));
		DO_API(void, il2cpp_set_temp_dir, (const char *temp_path));
		DO_API(void, il2cpp_set_commandline_arguments, (int argc, const char *const argv[], const char *basedir));
		DO_API(void, il2cpp_set_commandline_arguments_utf16, (int argc, const Il2CppChar *const argv[], const char *basedir));
		DO_API(void, il2cpp_set_config_utf16, (const Il2CppChar *executablePath));
		DO_API(void, il2cpp_set_config, (const char *executablePath));

		DO_API(void, il2cpp_set_memory_callbacks, (Il2CppMemoryCallbacks * callbacks));
		DO_API(const Il2CppImage *, il2cpp_get_corlib, ());
		DO_API(void, il2cpp_add_internal_call, (const char *name, Il2CppMethodPointer method));
		DO_API(Il2CppMethodPointer, il2cpp_resolve_icall, (const char *name));

		DO_API(void *, il2cpp_alloc, (size_t size));
		DO_API(void, il2cpp_free, (void *ptr));

		// array
		DO_API(Il2CppClass *, il2cpp_array_class_get, (Il2CppClass * element_class, uint32_t rank));
		DO_API(uint32_t, il2cpp_array_length, (Il2CppArray * array));
		DO_API(uint32_t, il2cpp_array_get_byte_length, (Il2CppArray * array));
		DO_API(Il2CppArray *, il2cpp_array_new, (Il2CppClass * elementTypeInfo, il2cpp_array_size_t length));
		DO_API(Il2CppArray *, il2cpp_array_new_specific, (Il2CppClass * arrayTypeInfo, il2cpp_array_size_t length));
		DO_API(Il2CppArray *, il2cpp_array_new_full, (Il2CppClass * array_class, il2cpp_array_size_t * lengths, il2cpp_array_size_t * lower_bounds));
		DO_API(Il2CppClass *, il2cpp_bounded_array_class_get, (Il2CppClass * element_class, uint32_t rank, bool bounded));
		DO_API(int, il2cpp_array_element_size, (const Il2CppClass *array_class));

		// assembly
		DO_API(const Il2CppImage *, il2cpp_assembly_get_image, (const Il2CppAssembly *assembly));

		// class
		DO_API(void, il2cpp_class_for_each, (void (*klassReportFunc)(Il2CppClass * klass, void *userData), void *userData));
		DO_API(const Il2CppType *, il2cpp_class_enum_basetype, (Il2CppClass * klass));
		DO_API(bool, il2cpp_class_is_generic, (const Il2CppClass *klass));
		DO_API(bool, il2cpp_class_is_inflated, (const Il2CppClass *klass));
		DO_API(bool, il2cpp_class_is_assignable_from, (Il2CppClass * klass, Il2CppClass * oklass));
		DO_API(bool, il2cpp_class_is_subclass_of, (Il2CppClass * klass, Il2CppClass * klassc, bool check_interfaces));
		DO_API(bool, il2cpp_class_has_parent, (Il2CppClass * klass, Il2CppClass * klassc));
		DO_API(Il2CppClass *, il2cpp_class_from_il2cpp_type, (const Il2CppType *type));
		DO_API(Il2CppClass *, il2cpp_class_from_name, (const Il2CppImage *image, const char *namespaze, const char *name));
		DO_API(Il2CppClass *, il2cpp_class_from_system_type, (Il2CppReflectionType * type));
		DO_API(Il2CppClass *, il2cpp_class_get_element_class, (Il2CppClass * klass));
		DO_API(const EventInfo *, il2cpp_class_get_events, (Il2CppClass * klass, void **iter));
		DO_API(FieldInfo *, il2cpp_class_get_fields, (Il2CppClass * klass, void **iter));
		DO_API(Il2CppClass *, il2cpp_class_get_nested_types, (Il2CppClass * klass, void **iter));
		DO_API(Il2CppClass *, il2cpp_class_get_interfaces, (Il2CppClass * klass, void **iter));
		DO_API(const PropertyInfo *, il2cpp_class_get_properties, (Il2CppClass * klass, void **iter));
		DO_API(const PropertyInfo *, il2cpp_class_get_property_from_name, (Il2CppClass * klass, const char *name));
		DO_API(FieldInfo *, il2cpp_class_get_field_from_name, (Il2CppClass * klass, const char *name));
		DO_API(const MethodInfo *, il2cpp_class_get_methods, (Il2CppClass * klass, void **iter));
		DO_API(const MethodInfo *, il2cpp_class_get_method_from_name, (Il2CppClass * klass, const char *name, int argsCount));
		DO_API(const char *, il2cpp_class_get_name, (Il2CppClass * klass));
		DO_API(void, il2cpp_type_get_name_chunked, (const Il2CppType *type, void (*chunkReportFunc)(void *data, void *userData), void *userData));
		DO_API(const char *, il2cpp_class_get_namespace, (Il2CppClass * klass));
		DO_API(Il2CppClass *, il2cpp_class_get_parent, (Il2CppClass * klass));
		DO_API(Il2CppClass *, il2cpp_class_get_declaring_type, (Il2CppClass * klass));
		DO_API(int32_t, il2cpp_class_instance_size, (Il2CppClass * klass));
		DO_API(size_t, il2cpp_class_num_fields, (const Il2CppClass *enumKlass));
		DO_API(bool, il2cpp_class_is_valuetype, (const Il2CppClass *klass));
		DO_API(int32_t, il2cpp_class_value_size, (Il2CppClass * klass, uint32_t * align));
		DO_API(bool, il2cpp_class_is_blittable, (const Il2CppClass *klass));
		DO_API(int, il2cpp_class_get_flags, (const Il2CppClass *klass));
		DO_API(bool, il2cpp_class_is_abstract, (const Il2CppClass *klass));
		DO_API(bool, il2cpp_class_is_interface, (const Il2CppClass *klass));
		DO_API(int, il2cpp_class_array_element_size, (const Il2CppClass *klass));
		DO_API(Il2CppClass *, il2cpp_class_from_type, (const Il2CppType *type));
		DO_API(const Il2CppType *, il2cpp_class_get_type, (Il2CppClass * klass));
		DO_API(uint32_t, il2cpp_class_get_type_token, (Il2CppClass * klass));
		DO_API(bool, il2cpp_class_has_attribute, (Il2CppClass * klass, Il2CppClass * attr_class));
		DO_API(bool, il2cpp_class_has_references, (Il2CppClass * klass));
		DO_API(bool, il2cpp_class_is_enum, (const Il2CppClass *klass));
		DO_API(const Il2CppImage *, il2cpp_class_get_image, (Il2CppClass * klass));
		DO_API(const char *, il2cpp_class_get_assemblyname, (const Il2CppClass *klass));
		DO_API(int, il2cpp_class_get_rank, (const Il2CppClass *klass));
		DO_API(uint32_t, il2cpp_class_get_data_size, (const Il2CppClass *klass));
		DO_API(void *, il2cpp_class_get_static_field_data, (const Il2CppClass *klass));

		// testing only
		DO_API(size_t, il2cpp_class_get_bitmap_size, (const Il2CppClass *klass));
		DO_API(void, il2cpp_class_get_bitmap, (Il2CppClass * klass, size_t * bitmap));

		// stats
		DO_API(bool, il2cpp_stats_dump_to_file, (const char *path));
		DO_API(uint64_t, il2cpp_stats_get_value, (Il2CppStat stat));

		// domain
		DO_API(Il2CppDomain *, il2cpp_domain_get, ());
		DO_API(const Il2CppAssembly *, il2cpp_domain_assembly_open, (Il2CppDomain * domain, const char *name));
		DO_API(const Il2CppAssembly **, il2cpp_domain_get_assemblies, (const Il2CppDomain *domain, size_t *size));

		// exception
		DO_API_NO_RETURN(void, il2cpp_raise_exception, (Il2CppException *));
		DO_API(Il2CppException *, il2cpp_exception_from_name_msg, (const Il2CppImage *image, const char *name_space, const char *name, const char *msg));
		DO_API(Il2CppException *, il2cpp_get_exception_argument_null, (const char *arg));
		DO_API(void, il2cpp_format_exception, (const Il2CppException *ex, char *message, int message_size));
		DO_API(void, il2cpp_format_stack_trace, (const Il2CppException *ex, char *output, int output_size));
		DO_API(void, il2cpp_unhandled_exception, (Il2CppException *));
		DO_API(void, il2cpp_native_stack_trace, (const Il2CppException *ex, uintptr_t **addresses, int *numFrames, char **imageUUID, char **imageName));

		// field
		DO_API(int, il2cpp_field_get_flags, (FieldInfo * field));
		DO_API(const char *, il2cpp_field_get_name, (FieldInfo * field));
		DO_API(Il2CppClass *, il2cpp_field_get_parent, (FieldInfo * field));
		DO_API(size_t, il2cpp_field_get_offset, (FieldInfo * field));
		DO_API(const Il2CppType *, il2cpp_field_get_type, (FieldInfo * field));
		DO_API(void, il2cpp_field_get_value, (Il2CppObject * obj, FieldInfo * field, void *value));
		DO_API(Il2CppObject *, il2cpp_field_get_value_object, (FieldInfo * field, Il2CppObject * obj));
		DO_API(bool, il2cpp_field_has_attribute, (FieldInfo * field, Il2CppClass * attr_class));
		DO_API(void, il2cpp_field_set_value, (Il2CppObject * obj, FieldInfo * field, void *value));
		DO_API(void, il2cpp_field_static_get_value, (FieldInfo * field, void *value));
		DO_API(void, il2cpp_field_static_set_value, (FieldInfo * field, void *value));
		DO_API(void, il2cpp_field_set_value_object, (Il2CppObject * instance, FieldInfo * field, Il2CppObject * value));
		DO_API(bool, il2cpp_field_is_literal, (FieldInfo * field));
		// gc
		DO_API(void, il2cpp_gc_collect, (int maxGenerations));
		DO_API(int32_t, il2cpp_gc_collect_a_little, ());
		DO_API(void, il2cpp_gc_start_incremental_collection, ());
		DO_API(void, il2cpp_gc_disable, ());
		DO_API(void, il2cpp_gc_enable, ());
		DO_API(bool, il2cpp_gc_is_disabled, ());
		DO_API(void, il2cpp_gc_set_mode, (Il2CppGCMode mode));
		DO_API(int64_t, il2cpp_gc_get_max_time_slice_ns, ());
		DO_API(void, il2cpp_gc_set_max_time_slice_ns, (int64_t maxTimeSlice));
		DO_API(bool, il2cpp_gc_is_incremental, ());
		DO_API(int64_t, il2cpp_gc_get_used_size, ());
		DO_API(int64_t, il2cpp_gc_get_heap_size, ());
		DO_API(void, il2cpp_gc_wbarrier_set_field, (Il2CppObject * obj, void **targetAddress, void *object));
		DO_API(bool, il2cpp_gc_has_strict_wbarriers, ());
		DO_API(void, il2cpp_gc_set_external_allocation_tracker, (void (*func)(void *, size_t, int)));
		DO_API(void, il2cpp_gc_set_external_wbarrier_tracker, (void (*func)(void **)));
		DO_API(void, il2cpp_gc_foreach_heap, (void (*func)(void *data, void *userData), void *userData));
		DO_API(void, il2cpp_stop_gc_world, ());
		DO_API(void, il2cpp_start_gc_world, ());
		DO_API(void *, il2cpp_gc_alloc_fixed, (size_t size));
		DO_API(void, il2cpp_gc_free_fixed, (void *address));
		// gchandle
		DO_API(uint32_t, il2cpp_gchandle_new, (Il2CppObject * obj, bool pinned));
		DO_API(uint32_t, il2cpp_gchandle_new_weakref, (Il2CppObject * obj, bool track_resurrection));
		DO_API(Il2CppObject *, il2cpp_gchandle_get_target, (uint32_t gchandle));
		DO_API(void, il2cpp_gchandle_free, (uint32_t gchandle));
		DO_API(void, il2cpp_gchandle_foreach_get_target, (void (*func)(void *data, void *userData), void *userData));

		// vm runtime info
		DO_API(uint32_t, il2cpp_object_header_size, ());
		DO_API(uint32_t, il2cpp_array_object_header_size, ());
		DO_API(uint32_t, il2cpp_offset_of_array_length_in_array_object_header, ());
		DO_API(uint32_t, il2cpp_offset_of_array_bounds_in_array_object_header, ());
		DO_API(uint32_t, il2cpp_allocation_granularity, ());

		// liveness
		DO_API(void *, il2cpp_unity_liveness_allocate_struct, (Il2CppClass * filter, int max_object_count, il2cpp_register_object_callback callback, void *userdata, il2cpp_liveness_reallocate_callback reallocate));
		DO_API(void, il2cpp_unity_liveness_calculation_from_root, (Il2CppObject * root, void *state));
		DO_API(void, il2cpp_unity_liveness_calculation_from_statics, (void *state));
		DO_API(void, il2cpp_unity_liveness_finalize, (void *state));
		DO_API(void, il2cpp_unity_liveness_free_struct, (void *state));

		// method
		DO_API(const Il2CppType *, il2cpp_method_get_return_type, (const MethodInfo *method));
		DO_API(Il2CppClass *, il2cpp_method_get_declaring_type, (const MethodInfo *method));
		DO_API(const char *, il2cpp_method_get_name, (const MethodInfo *method));
		DO_API(const MethodInfo *, il2cpp_method_get_from_reflection, (const Il2CppReflectionMethod *method));
		DO_API(Il2CppReflectionMethod *, il2cpp_method_get_object, (const MethodInfo *method, Il2CppClass *refclass));
		DO_API(bool, il2cpp_method_is_generic, (const MethodInfo *method));
		DO_API(bool, il2cpp_method_is_inflated, (const MethodInfo *method));
		DO_API(bool, il2cpp_method_is_instance, (const MethodInfo *method));
		DO_API(uint32_t, il2cpp_method_get_param_count, (const MethodInfo *method));
		DO_API(const Il2CppType *, il2cpp_method_get_param, (const MethodInfo *method, uint32_t index));
		DO_API(Il2CppClass *, il2cpp_method_get_class, (const MethodInfo *method));
		DO_API(bool, il2cpp_method_has_attribute, (const MethodInfo *method, Il2CppClass *attr_class));
		DO_API(uint32_t, il2cpp_method_get_flags, (const MethodInfo *method, uint32_t *iflags));
		DO_API(uint32_t, il2cpp_method_get_token, (const MethodInfo *method));
		DO_API(const char *, il2cpp_method_get_param_name, (const MethodInfo *method, uint32_t index));

// profiler
#if IL2CPP_ENABLE_PROFILER

		DO_API(void, il2cpp_profiler_install, (Il2CppProfiler * prof, Il2CppProfileFunc shutdown_callback));
		DO_API(void, il2cpp_profiler_set_events, (Il2CppProfileFlags events));
		DO_API(void, il2cpp_profiler_install_enter_leave, (Il2CppProfileMethodFunc enter, Il2CppProfileMethodFunc fleave));
		DO_API(void, il2cpp_profiler_install_allocation, (Il2CppProfileAllocFunc callback));
		DO_API(void, il2cpp_profiler_install_gc, (Il2CppProfileGCFunc callback, Il2CppProfileGCResizeFunc heap_resize_callback));
		DO_API(void, il2cpp_profiler_install_fileio, (Il2CppProfileFileIOFunc callback));
		DO_API(void, il2cpp_profiler_install_thread, (Il2CppProfileThreadFunc start, Il2CppProfileThreadFunc end));

#endif

		// property
		DO_API(uint32_t, il2cpp_property_get_flags, (PropertyInfo * prop));
		DO_API(const MethodInfo *, il2cpp_property_get_get_method, (PropertyInfo * prop));
		DO_API(const MethodInfo *, il2cpp_property_get_set_method, (PropertyInfo * prop));
		DO_API(const char *, il2cpp_property_get_name, (PropertyInfo * prop));
		DO_API(Il2CppClass *, il2cpp_property_get_parent, (PropertyInfo * prop));

		// object
		DO_API(Il2CppClass *, il2cpp_object_get_class, (Il2CppObject * obj));
		DO_API(uint32_t, il2cpp_object_get_size, (Il2CppObject * obj));
		DO_API(const MethodInfo *, il2cpp_object_get_virtual_method, (Il2CppObject * obj, const MethodInfo *method));
		DO_API(Il2CppObject *, il2cpp_object_new, (const Il2CppClass *klass));
		DO_API(void *, il2cpp_object_unbox, (Il2CppObject * obj));

		DO_API(Il2CppObject *, il2cpp_value_box, (Il2CppClass * klass, void *data));

		// monitor
		DO_API(void, il2cpp_monitor_enter, (Il2CppObject * obj));
		DO_API(bool, il2cpp_monitor_try_enter, (Il2CppObject * obj, uint32_t timeout));
		DO_API(void, il2cpp_monitor_exit, (Il2CppObject * obj));
		DO_API(void, il2cpp_monitor_pulse, (Il2CppObject * obj));
		DO_API(void, il2cpp_monitor_pulse_all, (Il2CppObject * obj));
		DO_API(void, il2cpp_monitor_wait, (Il2CppObject * obj));
		DO_API(bool, il2cpp_monitor_try_wait, (Il2CppObject * obj, uint32_t timeout));

		// runtime
		DO_API(Il2CppObject *, il2cpp_runtime_invoke, (const MethodInfo *method, void *obj, void **params, Il2CppException **exc));
		DO_API(Il2CppObject *, il2cpp_runtime_invoke_convert_args, (const MethodInfo *method, void *obj, Il2CppObject **params, int paramCount, Il2CppException **exc));
		DO_API(void, il2cpp_runtime_class_init, (Il2CppClass * klass));
		DO_API(void, il2cpp_runtime_object_init, (Il2CppObject * obj));

		DO_API(void, il2cpp_runtime_object_init_exception, (Il2CppObject * obj, Il2CppException * *exc));

		DO_API(void, il2cpp_runtime_unhandled_exception_policy_set, (Il2CppRuntimeUnhandledExceptionPolicy value));

		// string
		DO_API(int32_t, il2cpp_string_length, (Il2CppString * str));
		DO_API(Il2CppChar *, il2cpp_string_chars, (Il2CppString * str));
		DO_API(Il2CppString *, il2cpp_string_new, (const char *str));
		DO_API(Il2CppString *, il2cpp_string_new_len, (const char *str, uint32_t length));
		DO_API(Il2CppString *, il2cpp_string_new_utf16, (const Il2CppChar *text, int32_t len));
		DO_API(Il2CppString *, il2cpp_string_new_wrapper, (const char *str));
		DO_API(Il2CppString *, il2cpp_string_intern, (Il2CppString * str));
		DO_API(Il2CppString *, il2cpp_string_is_interned, (Il2CppString * str));

		// thread
		DO_API(Il2CppThread *, il2cpp_thread_current, ());
		DO_API(Il2CppThread *, il2cpp_thread_attach, (Il2CppDomain * domain));
		DO_API(void, il2cpp_thread_detach, (Il2CppThread * thread));

		DO_API(Il2CppThread **, il2cpp_thread_get_all_attached_threads, (size_t * size));
		DO_API(bool, il2cpp_is_vm_thread, (Il2CppThread * thread));

		// stacktrace
		DO_API(void, il2cpp_current_thread_walk_frame_stack, (Il2CppFrameWalkFunc func, void *user_data));
		DO_API(void, il2cpp_thread_walk_frame_stack, (Il2CppThread * thread, Il2CppFrameWalkFunc func, void *user_data));
		DO_API(bool, il2cpp_current_thread_get_top_frame, (Il2CppStackFrameInfo * frame));
		DO_API(bool, il2cpp_thread_get_top_frame, (Il2CppThread * thread, Il2CppStackFrameInfo * frame));
		DO_API(bool, il2cpp_current_thread_get_frame_at, (int32_t offset, Il2CppStackFrameInfo * frame));
		DO_API(bool, il2cpp_thread_get_frame_at, (Il2CppThread * thread, int32_t offset, Il2CppStackFrameInfo * frame));
		DO_API(int32_t, il2cpp_current_thread_get_stack_depth, ());
		DO_API(int32_t, il2cpp_thread_get_stack_depth, (Il2CppThread * thread));
		DO_API(void, il2cpp_override_stack_backtrace, (Il2CppBacktraceFunc stackBacktraceFunc));

		// type
		DO_API(Il2CppObject *, il2cpp_type_get_object, (const Il2CppType *type));
		DO_API(int, il2cpp_type_get_type, (const Il2CppType *type));
		DO_API(Il2CppClass *, il2cpp_type_get_class_or_element_class, (const Il2CppType *type));
		DO_API(char *, il2cpp_type_get_name, (const Il2CppType *type));
		DO_API(bool, il2cpp_type_is_byref, (const Il2CppType *type));
		DO_API(uint32_t, il2cpp_type_get_attrs, (const Il2CppType *type));
		DO_API(bool, il2cpp_type_equals, (const Il2CppType *type, const Il2CppType *otherType));
		DO_API(char *, il2cpp_type_get_assembly_qualified_name, (const Il2CppType *type));
		DO_API(bool, il2cpp_type_is_static, (const Il2CppType *type));
		DO_API(bool, il2cpp_type_is_pointer_type, (const Il2CppType *type));

		// image
		DO_API(const Il2CppAssembly *, il2cpp_image_get_assembly, (const Il2CppImage *image));
		DO_API(const char *, il2cpp_image_get_name, (const Il2CppImage *image));
		DO_API(const char *, il2cpp_image_get_filename, (const Il2CppImage *image));
		DO_API(const MethodInfo *, il2cpp_image_get_entry_point, (const Il2CppImage *image));

		DO_API(size_t, il2cpp_image_get_class_count, (const Il2CppImage *image));
		DO_API(const Il2CppClass *, il2cpp_image_get_class, (const Il2CppImage *image, size_t index));

		// Memory information
		DO_API(Il2CppManagedMemorySnapshot *, il2cpp_capture_memory_snapshot, ());
		DO_API(void, il2cpp_free_captured_memory_snapshot, (Il2CppManagedMemorySnapshot * snapshot));

		DO_API(void, il2cpp_set_find_plugin_callback, (Il2CppSetFindPlugInCallback method));

		// Logging
		DO_API(void, il2cpp_register_log_callback, (Il2CppLogCallback method));

		// Debugger
		DO_API(void, il2cpp_debugger_set_agent_options, (const char *options));
		DO_API(bool, il2cpp_is_debugger_attached, ());
		DO_API(void, il2cpp_register_debugger_agent_transport, (Il2CppDebuggerTransport * debuggerTransport));

		// Debug metadata
		DO_API(bool, il2cpp_debug_get_method_info, (const MethodInfo *, Il2CppMethodDebugInfo *methodDebugInfo));

		// TLS module
		DO_API(void, il2cpp_unity_install_unitytls_interface, (const void *unitytlsInterfaceStruct));

		// custom attributes
		DO_API(Il2CppCustomAttrInfo *, il2cpp_custom_attrs_from_class, (Il2CppClass * klass));
		DO_API(Il2CppCustomAttrInfo *, il2cpp_custom_attrs_from_method, (const MethodInfo *method));

		DO_API(Il2CppObject *, il2cpp_custom_attrs_get_attr, (Il2CppCustomAttrInfo * ainfo, Il2CppClass * attr_klass));
		DO_API(bool, il2cpp_custom_attrs_has_attr, (Il2CppCustomAttrInfo * ainfo, Il2CppClass * attr_klass));
		DO_API(Il2CppArray *, il2cpp_custom_attrs_construct, (Il2CppCustomAttrInfo * cinfo));

		DO_API(void, il2cpp_custom_attrs_free, (Il2CppCustomAttrInfo * ainfo));

		// Il2CppClass user data for GetComponent optimization
		DO_API(void, il2cpp_class_set_userdata, (Il2CppClass * klass, void *userdata));
		DO_API(int, il2cpp_class_get_userdata_offset, ());

		DO_API(void, il2cpp_set_default_thread_affinity, (int64_t affinity_mask));
	}
	return 1;
#undef DO_API
}

Il2CppString *CreateMonoString(const char *s)
{
	return il2cpp_string_new(s);
}

// ================================================================================================================ //
const Il2CppImage *Il2CppGetImageByName(const char *image)
{
	size_t size;
	const Il2CppAssembly **assemblies = il2cpp_domain_get_assemblies(il2cpp_domain_get(), &size);
	for (int i = 0; i < size; ++i)
	{
		const Il2CppImage *img = il2cpp_assembly_get_image(assemblies[i]);
		const char *img_name = il2cpp_image_get_name(img);
		if (strcmp(img_name, image) == 0)
		{
			return img;
		}
	}
	return 0;
}
// ================================================================================================================ //
Il2CppClass *Il2CppGetClassType(const char *image, const char *namespaze, const char *clazz)
{
	static std::map<std::string, Il2CppClass *> cache;

	std::string s = image;
	s += namespaze;
	s += clazz;

	if (cache.count(s) > 0)
		return cache[s];

	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return 0;
	}

	Il2CppClass *klass = il2cpp_class_from_name(img, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s!", clazz);
		return 0;
	}

	cache[s] = klass;
	return klass;
}
// ================================================================================================================ //
void *Il2CppCreateClassInstance(const char *image, const char *namespaze, const char *clazz)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return 0;
	}

	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s!", clazz);
		return 0;
	}

	void *obj = il2cpp_object_new(klass);
	if (!obj)
	{
		LOGI("Can't create object for %s", clazz);
		return 0;
	}
	return obj;
}
// ================================================================================================================ //
void *Il2CppCreateArray(const char *image, const char *namespaze, const char *clazz, size_t length)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return 0;
	}
	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s!", clazz);
		return 0;
	}
	return il2cpp_array_new(klass, length);
}
// ================================================================================================================ //
void Il2CppGetStaticFieldValue(const char *image, const char *namespaze, const char *clazz, const char *name, void *output)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return;
	}
	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s for field %s!", clazz, name);
		return;
	}

	FieldInfo *field = il2cpp_class_get_field_from_name(klass, name);
	if (!field)
	{
		LOGI("Can't find field %s in class %s!", name, clazz);
		return;
	}

	il2cpp_field_static_get_value(field, output);
}
// ================================================================================================================ //
void Il2CppSetStaticFieldValue(const char *image, const char *namespaze, const char *clazz, const char *name, void *value)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return;
	}
	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s for field %s!", clazz, name);
		return;
	}

	FieldInfo *field = il2cpp_class_get_field_from_name(klass, name);
	if (!field)
	{
		LOGI("Can't find field %s in class %s!", name, clazz);
		return;
	}

	il2cpp_field_static_set_value(field, value);
}
// ================================================================================================================ //
void *Il2CppGetMethodOffset(const char *image, const char *namespaze, const char *clazz, const char *name, int argsCount)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return 0;
	}

	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s for method %s!", clazz, name);
		return 0;
	}

	void **method = (void **)il2cpp_class_get_method_from_name(klass, name, argsCount);
	if (!method)
	{
		LOGI("Can't find method %s in class %s!", name, clazz);
		return 0;
	}
	LOGI("%s - [%s] %s::%s: %p", image, namespaze, clazz, name, *method);
	return *method;
}
// ================================================================================================================ //
const MethodInfo *Il2CppGetMethodOffset(const char *image, const char *namespaze, const char *clazz, const char *name, char **args, int argsCount)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return 0;
	}

	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s for method %s!", clazz, name);
		return 0;
	}

	void *iter = 0;
	int score = 0;
	const MethodInfo *method = il2cpp_class_get_methods(klass, &iter);
	while (method)
	{
		const char *fname = il2cpp_method_get_name(method);
		if (strcmp(fname, name) == 0)
		{
			for (int i = 0; i < argsCount; i++)
			{
				const Il2CppType *arg = il2cpp_method_get_param(method, i);
				if (arg)
				{
					const char *tname = il2cpp_type_get_name(arg);
					if (strcmp(tname, args[i]) == 0)
					{
						score++;
					}
					else
					{
						LOGI("Argument at index %d didn't matched requested argument!\n\tRequested: %s\n\tActual: %s\nnSkipping function...", i, args[i], tname);
						score = 0;
						goto skip;
					}
				}
			}
		}
	skip:
		if (score == argsCount)
		{
			LOGI("%s - [%s] %s::%s: %p", image, namespaze, clazz, name, *method);
			return method;
		}
		method = il2cpp_class_get_methods(klass, &iter);
	}
	LOGI("Cannot find function %s in class %s!", name, clazz);
	return 0;
}
// ================================================================================================================ //
size_t Il2CppGetFieldOffset(const char *image, const char *namespaze, const char *clazz, const char *name)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return -1;
	}
	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s for field %s!", clazz, name);
		return -1;
	}

	FieldInfo *field = il2cpp_class_get_field_from_name(klass, name);
	if (!field)
	{
		LOGI("Can't find field %s in class %s!", name, clazz);
		return -1;
	}
	auto result = il2cpp_field_get_offset(field);
	LOGI("%s - [%s] %s::%s: %p", image, namespaze, clazz, name, (void *)result);
	return result;
}
// ================================================================================================================ //
unsigned long Il2CppGetStaticFieldOffset(const char *image, const char *namespaze, const char *clazz, const char *name)
{
	const Il2CppImage *img = Il2CppGetImageByName(image);
	if (!img)
	{
		LOGI("Can't find image %s!", image);
		return -1;
	}
	Il2CppClass *klass = Il2CppGetClassType(image, namespaze, clazz);
	if (!klass)
	{
		LOGI("Can't find class %s for field %s!", clazz, name);
		return -1;
	}

	FieldInfo *field = il2cpp_class_get_field_from_name(klass, name);
	if (!field)
	{
		LOGI("Can't find field %s in class %s!", name, clazz);
		return -1;
	}
	return (unsigned long)((uint64_t)field->parent->static_fields + field->offset);
}
// ================================================================================================================ //
bool Il2CppIsAssembliesLoaded()
{
	size_t size;
	const Il2CppAssembly **assemblies = il2cpp_domain_get_assemblies(il2cpp_domain_get(), &size);
	return size != 0 && assemblies != 0;
}


void *getaddr(const char *dllname,const char *namespacename,const char *classname,const char *methodsname,int count){
    if (!il2cpp_domain_get || !il2cpp_thread_attach || !il2cpp_domain_get_assemblies || !il2cpp_assembly_get_image || !il2cpp_image_get_name || !il2cpp_class_from_name || !il2cpp_class_get_method_from_name) {
        LOGE("getaddr error: il2cpp API not initialized");
        return nullptr;
    }

    size_t size;
    auto domain = il2cpp_domain_get();
    if (!domain) {
        LOGE("getaddr error: il2cpp_domain_get() returned NULL for %s %s %s %s",dllname,namespacename,classname,methodsname);
        return nullptr;
    }
    
    il2cpp_thread_attach(domain);
    auto assemblies = il2cpp_domain_get_assemblies(domain, &size);
    if (!assemblies) {
        LOGE("getaddr error: il2cpp_domain_get_assemblies() returned NULL for %s %s %s %s",dllname,namespacename,classname,methodsname);
        return nullptr;
    }
    
    for (int i = 0; i < size; ++i) {
        auto image = il2cpp_assembly_get_image(assemblies[i]);
        if (strcmp(il2cpp_image_get_name(image), dllname) == 0) {
            auto USclass = il2cpp_class_from_name(image, namespacename, classname);//Namespace
            
            if (!USclass) {
                 LOGW("getaddr warning: Class not found %s.%s in image %s", namespacename, classname, dllname);
                 continue; // 继续查找其他可能的类或 Assembly
            }
            
            const MethodInfo* USmethod = il2cpp_class_get_method_from_name(USclass, methodsname, count);
            
            if (USmethod && USmethod->methodPointer) {
                void* US = (void *)USmethod->methodPointer;
                
                LOGI("Address found: %s %s::%s -> %p", dllname, classname, methodsname, US);
                return US; // 直接返回绝对地址
            } else {
                LOGW("getaddr warning: Method not found %s.%s::%s(%d) in image %s", namespacename, classname, methodsname, count, dllname);
            }
        }
    }
    LOGE("getaddr error: Target not found: %s | %s.%s(%d)", dllname, namespacename, classname, methodsname, count);
    return nullptr;
}

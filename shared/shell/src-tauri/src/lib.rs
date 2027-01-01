use serde_json::{json, Value};
use std::collections::HashMap;
use std::ffi::{c_char, CStr, CString};
use std::io::{Read, Write};
use std::net::TcpListener;
use std::os::raw::c_void;
use std::ptr;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Mutex, OnceLock};
use std::time::{Duration, Instant};
use tauri::menu::{Menu, MenuItem};
use tauri::tray::{MouseButton, TrayIconBuilder, TrayIconEvent};
use tauri::{Emitter, Manager, WindowEvent};

#[repr(C)]
struct AclCore {
    _private: [u8; 0],
}

#[repr(C)]
struct AclResult {
    code: i32,
    json: *mut c_char,
}

type CoreCall = unsafe extern "C" fn(*mut AclCore, *const c_char) -> AclResult;

unsafe extern "C" {
    fn acl_abi_version() -> u32;
    fn acl_core_create(options_json: *const c_char) -> *mut AclCore;
    fn acl_core_destroy(core: *mut AclCore);
    fn acl_core_set_event_sink(core: *mut AclCore, sink: Option<CoreEventSink>, user_data: *mut c_void);
    fn acl_system_ping(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_system_info(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bootstrap(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_dirs_ensure(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_config_get(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_config_update(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_skins_list(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_skin_select(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_skin_pack_save(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_microsoft_skin_lookup(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_skin_import(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_skin_update(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_skin_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_capes_list(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_cape_select(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_cape_import(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_cape_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_versions_list(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_select(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_catalog_java(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_download_source_probe(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_catalog_bedrock(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_loader_versions(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_accounts_status(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_microsoft_profile(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_microsoft_skin_apply(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_microsoft_cape_apply(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_account_begin_microsoft(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_account_begin_authorization(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_account_complete_authorization(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_launch_prepare(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_prepare(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_launch(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_install(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_install_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_meta_update(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_export_script(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_export_modpack(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_hash(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_detect(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_ensure(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_diagnose(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_repair(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_account_poll_microsoft(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_account_signout(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_account_switch(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_account_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_compatibility(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_runtime_install(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_runtime_uninstall(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_runtime_open(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_runtime_auto_update(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_game_install(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_install_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_launch(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_network_local_address(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_addon_list(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_addon_import(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_cape_select(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_skin_save(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_addon_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_resource_search(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_resource_install(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_resource_detail(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_launch_window_status(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_launch_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_overview(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_room_save(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_room_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_friend_save(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_friend_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_lan_alive(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_scan_lan(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_multiplayer_probe_stun(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_overview(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_refresh(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_room_publish(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_room_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_room_policy_set(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_room_policy_get(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_server_publish(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_lobby_server_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_terracotta_status(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_terracotta_install(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_terracotta_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_terracotta_start(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_terracotta_join(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_terracotta_reset(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_terracotta_stop(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_tunnel_start(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_tunnel_stop(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_bedrock_tunnel_status(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_send_code(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_register(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_verify_email(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_login(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_refresh_session(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_login_2fa(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_login_2fa_resend(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_logout(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_rename(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_set_avatar(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_link_microsoft(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_unlink_microsoft(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_2fa_code(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_2fa_enable(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_2fa_disable(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_delete_code(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_delete(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_sessions(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_session_revoke(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_password_change(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_account_password_reset(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_resource_search(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_resource_versions(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_resource_import_files(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_resource_install(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_resource_install_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_resource_library(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_resource_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_network_probe(request_json: *const c_char) -> AclResult;
    fn acl_skin_library_search(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_skin_library_texture_direct(request_json: *const c_char) -> AclResult;
    fn acl_friend_overview(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_add(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_request_respond(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_request_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_remove(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_update(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_invite_create(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_invite_respond(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_invite_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_join_request_create(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_join_request_respond(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_friend_join_request_cancel(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_cores(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_versions(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_inspect(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_install(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_list(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_prepare(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_configure(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_status(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_start(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_stop(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_server_backup(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_java_verify(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_repair(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_version_import_game(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_mods_scan(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_world_backups(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_world_backup(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_world_restore(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_web_fetch(core: *mut AclCore, request_json: *const c_char) -> AclResult;
    fn acl_free_string(value: *mut c_char);
}

type CoreEventSink = unsafe extern "C" fn(*mut c_void, *const c_char);

struct CoreState {
    ptr: *mut AclCore,
    lock: Mutex<()>,
}

unsafe impl Send for CoreState {}
unsafe impl Sync for CoreState {}

impl Drop for CoreState {
    fn drop(&mut self) {
        if !self.ptr.is_null() {
            unsafe { acl_core_destroy(self.ptr) };
            self.ptr = ptr::null_mut();
        }
    }
}

static APP_HANDLE: OnceLock<tauri::AppHandle> = OnceLock::new();

unsafe extern "C" fn core_event_sink(_user_data: *mut c_void, event_json: *const c_char) {
    if event_json.is_null() {
        return;
    }
    let text = unsafe { CStr::from_ptr(event_json) }.to_string_lossy().into_owned();
    let payload: Value = serde_json::from_str(&text).unwrap_or(Value::String(text));
    if let Some(app) = APP_HANDLE.get() {
        let _ = app.emit("acl://event", payload);
    }
}

fn invoke_core_ptr(ptr: *mut AclCore, function: CoreCall, request: Option<Value>) -> Result<Value, String> {
    let payload = request.unwrap_or_else(|| json!({})).to_string();
    let c_payload = CString::new(payload).map_err(|_| "request contains NUL byte".to_string())?;
    if ptr.is_null() {
        return Err("core is not initialized".to_string());
    }
    let result = unsafe { function(ptr, c_payload.as_ptr()) };
    if result.json.is_null() {
        return Err(format!("acl_core returned null JSON with code {}", result.code));
    }
    let text = unsafe { CStr::from_ptr(result.json) }.to_string_lossy().into_owned();
    unsafe { acl_free_string(result.json) };
    serde_json::from_str::<Value>(&text).map_err(|error| format!("invalid core JSON: {error}"))
}

fn call_core(state: &CoreState, function: CoreCall, request: Option<Value>) -> Result<Value, String> {
    let _guard = state.lock.lock().map_err(|_| "core lock poisoned".to_string())?;
    invoke_core_ptr(state.ptr, function, request)
}

async fn run_core_blocking(app: tauri::AppHandle, function: CoreCall, request: Option<Value>, parallel: bool) -> Result<Value, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let state = app.state::<CoreState>();
        if parallel {
            invoke_core_ptr(state.ptr, function, request)
        } else {
            call_core(&state, function, request)
        }
    })
    .await
    .map_err(|error| format!("core task failed: {error}"))?
}

macro_rules! core_command {
    ($name:ident, $ffi:ident) => {
        #[tauri::command]
        async fn $name(app: tauri::AppHandle, request: Option<Value>) -> Result<Value, String> {
            run_core_blocking(app, $ffi, request, false).await
        }
    };
}

macro_rules! core_command_async {
    ($name:ident, $ffi:ident) => {
        #[tauri::command]
        async fn $name(app: tauri::AppHandle, request: Option<Value>) -> Result<Value, String> {
            run_core_blocking(app, $ffi, request, false).await
        }
    };
}

macro_rules! core_command_parallel {
    ($name:ident, $ffi:ident) => {
        #[tauri::command]
        async fn $name(app: tauri::AppHandle, request: Option<Value>) -> Result<Value, String> {
            run_core_blocking(app, $ffi, request, true).await
        }
    };
}

core_command!(system_ping, acl_system_ping);
core_command!(system_info, acl_system_info);
core_command!(app_bootstrap, acl_bootstrap);
core_command!(dirs_ensure, acl_dirs_ensure);
core_command!(config_get, acl_config_get);
core_command!(config_update, acl_config_update);
core_command!(skins_list, acl_skins_list);
core_command!(skin_select, acl_skin_select);
core_command_async!(java_skin_pack_save, acl_java_skin_pack_save);
core_command_async!(microsoft_skin_lookup, acl_microsoft_skin_lookup);
core_command_async!(skin_import, acl_skin_import);
core_command!(skin_update, acl_skin_update);
core_command!(skin_remove, acl_skin_remove);
core_command!(capes_list, acl_capes_list);
core_command!(cape_select, acl_cape_select);
core_command_async!(cape_import, acl_cape_import);
core_command!(cape_remove, acl_cape_remove);
core_command!(versions_list, acl_versions_list);
core_command!(version_select, acl_version_select);
core_command_parallel!(catalog_java, acl_catalog_java);
core_command_parallel!(download_source_probe, acl_download_source_probe);
core_command_parallel!(catalog_bedrock, acl_catalog_bedrock);
core_command_parallel!(java_loader_versions, acl_java_loader_versions);
core_command!(accounts_status, acl_accounts_status);
core_command_async!(microsoft_profile, acl_microsoft_profile);
core_command_async!(microsoft_skin_apply, acl_microsoft_skin_apply);
core_command_async!(microsoft_cape_apply, acl_microsoft_cape_apply);
core_command_async!(account_begin_microsoft, acl_account_begin_microsoft);
core_command_async!(launch_prepare, acl_launch_prepare);
core_command_async!(java_prepare, acl_java_prepare);
core_command_async!(java_launch, acl_java_launch);
core_command_parallel!(java_install, acl_java_install);
core_command_parallel!(java_install_cancel, acl_java_install_cancel);
core_command!(version_remove, acl_version_remove);
core_command!(version_meta_update, acl_version_meta_update);
core_command!(version_export_script, acl_version_export_script);
core_command!(version_export_modpack, acl_version_export_modpack);
core_command!(version_hash, acl_version_hash);
core_command_async!(java_detect, acl_java_detect);
core_command_async!(java_ensure, acl_java_ensure);
core_command_async!(java_diagnose, acl_java_diagnose);
core_command_async!(java_repair, acl_java_repair);
core_command_async!(account_poll_microsoft, acl_account_poll_microsoft);
core_command!(account_signout, acl_account_signout);
core_command_async!(account_switch, acl_account_switch);
core_command!(account_remove, acl_account_remove);
core_command_parallel!(bedrock_compatibility, acl_bedrock_compatibility);
core_command_async!(bedrock_runtime_install, acl_bedrock_runtime_install);
core_command_async!(bedrock_runtime_uninstall, acl_bedrock_runtime_uninstall);
core_command_async!(bedrock_runtime_open, acl_bedrock_runtime_open);
core_command_async!(bedrock_runtime_auto_update, acl_bedrock_runtime_auto_update);
core_command_parallel!(bedrock_game_install, acl_bedrock_game_install);
core_command_parallel!(bedrock_install_cancel, acl_bedrock_install_cancel);
core_command_async!(bedrock_launch, acl_bedrock_launch);
core_command!(network_local_address, acl_network_local_address);
core_command!(bedrock_addon_list, acl_bedrock_addon_list);
core_command_async!(bedrock_addon_import, acl_bedrock_addon_import);
core_command!(bedrock_cape_select, acl_bedrock_cape_select);
core_command!(bedrock_skin_save, acl_bedrock_skin_save);
core_command!(bedrock_addon_remove, acl_bedrock_addon_remove);
core_command_async!(bedrock_resource_search, acl_bedrock_resource_search);
core_command_async!(bedrock_resource_install, acl_bedrock_resource_install);
core_command_async!(bedrock_resource_detail, acl_bedrock_resource_detail);
core_command_async!(launch_window_status, acl_launch_window_status);
core_command_async!(launch_cancel, acl_launch_cancel);
core_command!(multiplayer_overview, acl_multiplayer_overview);
core_command!(multiplayer_room_save, acl_multiplayer_room_save);
core_command!(multiplayer_room_remove, acl_multiplayer_room_remove);
core_command!(multiplayer_friend_save, acl_multiplayer_friend_save);
core_command!(multiplayer_friend_remove, acl_multiplayer_friend_remove);
core_command_async!(multiplayer_lan_alive, acl_multiplayer_lan_alive);
core_command_async!(multiplayer_scan_lan, acl_multiplayer_scan_lan);
core_command_async!(multiplayer_probe_stun, acl_multiplayer_probe_stun);
core_command!(lobby_overview, acl_lobby_overview);
core_command!(lobby_refresh, acl_lobby_refresh);
core_command!(lobby_room_publish, acl_lobby_room_publish);
core_command!(lobby_room_remove, acl_lobby_room_remove);
core_command!(lobby_room_policy_set, acl_lobby_room_policy_set);
core_command!(lobby_room_policy_get, acl_lobby_room_policy_get);
core_command!(lobby_server_publish, acl_lobby_server_publish);
core_command!(lobby_server_remove, acl_lobby_server_remove);
core_command!(terracotta_status, acl_terracotta_status);
core_command_parallel!(terracotta_install, acl_terracotta_install);
core_command_parallel!(terracotta_cancel, acl_terracotta_cancel);
core_command_parallel!(terracotta_stop, acl_terracotta_stop);
core_command_async!(terracotta_start, acl_terracotta_start);
core_command_async!(terracotta_join, acl_terracotta_join);
core_command_async!(terracotta_reset, acl_terracotta_reset);
core_command_async!(bedrock_tunnel_start, acl_bedrock_tunnel_start);
core_command_parallel!(bedrock_tunnel_stop, acl_bedrock_tunnel_stop);
core_command!(bedrock_tunnel_status, acl_bedrock_tunnel_status);
core_command_async!(friend_account_send_code, acl_friend_account_send_code);
core_command_async!(friend_account_register, acl_friend_account_register);
core_command_async!(friend_account_verify_email, acl_friend_account_verify_email);
core_command_async!(friend_account_login, acl_friend_account_login);
core_command_async!(friend_account_refresh_session, acl_friend_account_refresh_session);
core_command_async!(friend_account_login_2fa, acl_friend_account_login_2fa);
core_command_async!(friend_account_login_2fa_resend, acl_friend_account_login_2fa_resend);
core_command_async!(friend_account_logout, acl_friend_account_logout);
core_command_async!(friend_account_rename, acl_friend_account_rename);
core_command_async!(friend_account_set_avatar, acl_friend_account_set_avatar);
core_command!(friend_account_link_microsoft, acl_friend_account_link_microsoft);
core_command!(friend_account_unlink_microsoft, acl_friend_account_unlink_microsoft);
core_command_async!(friend_account_2fa_code, acl_friend_account_2fa_code);
core_command_async!(friend_account_2fa_enable, acl_friend_account_2fa_enable);
core_command_async!(friend_account_2fa_disable, acl_friend_account_2fa_disable);
core_command_async!(friend_account_delete_code, acl_friend_account_delete_code);
core_command_async!(friend_account_delete, acl_friend_account_delete);
core_command_async!(friend_account_sessions, acl_friend_account_sessions);
core_command_async!(friend_account_session_revoke, acl_friend_account_session_revoke);
core_command_async!(friend_account_password_change, acl_friend_account_password_change);
core_command_async!(friend_account_password_reset, acl_friend_account_password_reset);
core_command_parallel!(resource_search, acl_resource_search);
core_command_parallel!(resource_versions, acl_resource_versions);
core_command_async!(resource_import_files, acl_resource_import_files);
core_command_async!(resource_install, acl_resource_install);
core_command_async!(resource_install_cancel, acl_resource_install_cancel);
core_command!(resource_library, acl_resource_library);
core_command!(resource_remove, acl_resource_remove);
#[tauri::command]
async fn network_status(request: Option<Value>) -> Result<Value, String> {
    let payload = request.unwrap_or_else(|| json!({})).to_string();
    let c_payload = CString::new(payload).map_err(|_| "request contains NUL byte".to_string())?;
    tauri::async_runtime::spawn_blocking(move || {
        let result = unsafe { acl_network_probe(c_payload.as_ptr()) };
        if result.json.is_null() {
            return Err(format!("acl_core returned null JSON with code {}", result.code));
        }
        let text = unsafe { CStr::from_ptr(result.json) }.to_string_lossy().into_owned();
        unsafe { acl_free_string(result.json) };
        serde_json::from_str::<Value>(&text).map_err(|error| format!("invalid core JSON: {error}"))
    })
    .await
    .map_err(|error| format!("core task failed: {error}"))?
}
core_command_parallel!(skin_library_search, acl_skin_library_search);
#[tauri::command]
async fn skin_library_texture(request: Option<Value>) -> Result<Value, String> {
    let payload = request.unwrap_or_else(|| json!({})).to_string();
    let c_payload = CString::new(payload).map_err(|_| "request contains NUL byte".to_string())?;
    tauri::async_runtime::spawn_blocking(move || {
        let result = unsafe { acl_skin_library_texture_direct(c_payload.as_ptr()) };
        if result.json.is_null() {
            return Err(format!("acl_core returned null JSON with code {}", result.code));
        }
        let text = unsafe { CStr::from_ptr(result.json) }.to_string_lossy().into_owned();
        unsafe { acl_free_string(result.json) };
        serde_json::from_str::<Value>(&text).map_err(|error| format!("invalid core JSON: {error}"))
    })
    .await
    .map_err(|error| format!("core task failed: {error}"))?
}
core_command!(friend_overview, acl_friend_overview);
core_command!(friend_add, acl_friend_add);
core_command!(friend_request_respond, acl_friend_request_respond);
core_command!(friend_request_cancel, acl_friend_request_cancel);
core_command!(friend_remove, acl_friend_remove);
core_command!(friend_update, acl_friend_update);
core_command_async!(friend_invite_create, acl_friend_invite_create);
core_command!(friend_invite_respond, acl_friend_invite_respond);
core_command!(friend_invite_cancel, acl_friend_invite_cancel);
core_command_async!(friend_join_request_create, acl_friend_join_request_create);
core_command_async!(friend_join_request_respond, acl_friend_join_request_respond);
core_command!(friend_join_request_cancel, acl_friend_join_request_cancel);
core_command!(server_cores, acl_server_cores);
core_command_async!(server_versions, acl_server_versions);
core_command_async!(server_inspect, acl_server_inspect);
core_command_async!(server_install, acl_server_install);
core_command!(server_list, acl_server_list);
core_command_async!(server_prepare, acl_server_prepare);
core_command!(server_configure, acl_server_configure);
core_command!(server_status, acl_server_status);
core_command_async!(server_start, acl_server_start);
core_command_async!(server_stop, acl_server_stop);
core_command!(server_backup, acl_server_backup);
core_command!(java_verify, acl_java_verify);
core_command_async!(version_repair, acl_version_repair);
core_command_async!(version_import_game, acl_version_import_game);
core_command!(mods_scan, acl_mods_scan);
core_command!(world_backups, acl_world_backups);
core_command_async!(world_backup, acl_world_backup);
core_command_async!(world_restore, acl_world_restore);
core_command_parallel!(web_fetch, acl_web_fetch);

#[derive(Default)]
struct BrowserLoginStore {
    generation: u64,
    status: String,
    message: String,
    code: String,
    state: String,
    linked_payload: Value,
    expires_at: Option<Instant>,
}

static BROWSER_LOGIN: OnceLock<Mutex<BrowserLoginStore>> = OnceLock::new();
static BROWSER_GENERATION: AtomicU64 = AtomicU64::new(1);

fn browser_login_store() -> &'static Mutex<BrowserLoginStore> {
    BROWSER_LOGIN.get_or_init(|| Mutex::new(BrowserLoginStore::default()))
}

fn ok_envelope(data: Value) -> Value {
    json!({"apiVersion": 1, "ok": true, "data": data, "error": null})
}

fn percent_decode(input: &str) -> String {
    let bytes = input.as_bytes();
    let mut output = Vec::with_capacity(bytes.len());
    let mut index = 0;
    while index < bytes.len() {
        if bytes[index] == b'%' && index + 2 < bytes.len() {
            let high = (bytes[index + 1] as char).to_digit(16);
            let low = (bytes[index + 2] as char).to_digit(16);
            if let (Some(high), Some(low)) = (high, low) {
                output.push(((high << 4) | low) as u8);
                index += 3;
                continue;
            }
        }
        if bytes[index] == b'+' {
            output.push(b' ');
        } else {
            output.push(bytes[index]);
        }
        index += 1;
    }
    String::from_utf8_lossy(&output).into_owned()
}

fn parse_query(query: &str) -> HashMap<String, String> {
    let mut params = HashMap::new();
    for pair in query.split('&') {
        if pair.is_empty() {
            continue;
        }
        let (key, value) = pair.split_once('=').unwrap_or((pair, ""));
        params.insert(percent_decode(key), percent_decode(value));
    }
    params
}

fn launch_external_url(url: &str) -> Result<bool, String> {
    #[cfg(target_os = "windows")]
    let child: std::io::Result<bool> = {
        use std::os::windows::ffi::OsStrExt;
        #[link(name = "shell32")]
        unsafe extern "system" {
            fn ShellExecuteW(window: *mut c_void, operation: *const u16, file: *const u16, parameters: *const u16, directory: *const u16, show: i32) -> *mut c_void;
        }
        let operation: Vec<u16> = std::ffi::OsStr::new("open").encode_wide().chain(std::iter::once(0)).collect();
        let target: Vec<u16> = std::ffi::OsStr::new(url).encode_wide().chain(std::iter::once(0)).collect();
        let result = unsafe { ShellExecuteW(ptr::null_mut(), operation.as_ptr(), target.as_ptr(), ptr::null(), ptr::null(), 1) };
        if result as isize > 32 {
            Ok(true)
        } else {
            Err(std::io::Error::new(std::io::ErrorKind::Other, format!("ShellExecuteW failed: {}", result as isize)))
        }
    };
    #[cfg(target_os = "macos")]
    let child = std::process::Command::new("open").arg(url).spawn();
    #[cfg(all(unix, not(target_os = "macos")))]
    let child = std::process::Command::new("xdg-open")
        .arg(url)
        .stdout(std::process::Stdio::null())
        .stderr(std::process::Stdio::null())
        .spawn();
    child.map(|_| true).map_err(|error| format!("无法打开浏览器：{error}"))
}

fn bind_login_listeners() -> Result<(Vec<TcpListener>, u16), String> {
    for attempt in 0..8 {
        let ipv4 = TcpListener::bind("127.0.0.1:0").map_err(|error| format!("无法启动本地登录回调：{error}"))?;
        let port = ipv4.local_addr().map_err(|error| format!("无法读取本地回调端口：{error}"))?.port();
        let mut listeners = vec![ipv4];
        match TcpListener::bind(std::net::SocketAddr::from((std::net::Ipv6Addr::LOCALHOST, port))) {
            Ok(ipv6) => {
                listeners.push(ipv6);
                for listener in &listeners {
                    let _ = listener.set_nonblocking(true);
                }
                return Ok((listeners, port));
            }
            Err(error) if error.kind() == std::io::ErrorKind::AddrInUse && attempt < 7 => continue,
            Err(_) => {
                for listener in &listeners {
                    let _ = listener.set_nonblocking(true);
                }
                return Ok((listeners, port));
            }
        }
    }
    Err("无法启动本地登录回调".to_string())
}

struct LoginListeners(Vec<TcpListener>);

impl LoginListeners {
    fn set_nonblocking(&self, nonblocking: bool) -> std::io::Result<()> {
        for listener in &self.0 {
            listener.set_nonblocking(nonblocking)?;
        }
        Ok(())
    }

    fn accept(&self) -> std::io::Result<(std::net::TcpStream, std::net::SocketAddr)> {
        let mut last_error = None;
        for listener in &self.0 {
            match listener.accept() {
                Ok(connection) => return Ok(connection),
                Err(error) if error.kind() == std::io::ErrorKind::WouldBlock => last_error = Some(error),
                Err(error) => return Err(error),
            }
        }
        Err(last_error.unwrap_or_else(|| std::io::Error::new(std::io::ErrorKind::WouldBlock, "no loopback listener")))
    }
}

#[tauri::command]
async fn account_begin_authorization(app: tauri::AppHandle, request: Option<Value>) -> Result<Value, String> {
    let _ = request;
    let (bound_listeners, port) = bind_login_listeners()?;
    let listener = LoginListeners(bound_listeners);
    let redirect_uri = format!("http://localhost:{port}");
    let generation = BROWSER_GENERATION.fetch_add(1, Ordering::SeqCst) + 1;
    {
        let mut store = browser_login_store().lock().map_err(|_| "login store lock poisoned".to_string())?;
        store.generation = generation;
        store.status = "starting".to_string();
        store.message.clear();
        store.code.clear();
        store.state.clear();
        store.linked_payload = Value::Null;
        store.expires_at = None;
    }
    let mut envelope =
        run_core_blocking(app, acl_account_begin_authorization, Some(json!({"redirectUri": redirect_uri})), false).await?;
    if envelope.get("ok").and_then(Value::as_bool) != Some(true) {
        let mut store = browser_login_store().lock().map_err(|_| "login store lock poisoned".to_string())?;
        if store.generation == generation {
            store.status = "idle".to_string();
        }
        return Ok(envelope);
    }
    let auth_url = envelope["data"]["authUrl"].as_str().unwrap_or("").to_string();
    let opened = launch_external_url(&auth_url).unwrap_or(false);
    {
        let mut store = browser_login_store().lock().map_err(|_| "login store lock poisoned".to_string())?;
        if store.generation == generation {
            store.status = "waiting".to_string();
            store.expires_at = Some(Instant::now() + Duration::from_secs(300));
        }
    }
    let _ = listener.set_nonblocking(true);
    std::thread::spawn(move || {
        let deadline = Instant::now() + Duration::from_secs(300);
        loop {
            {
                let Ok(store) = browser_login_store().lock() else {
                    return;
                };
                if store.generation != generation {
                    return;
                }
            }
            match listener.accept() {
                Ok((mut stream, _)) => {
                    let _ = stream.set_read_timeout(Some(Duration::from_secs(2)));
                    let mut buffer = [0u8; 8192];
                    let mut total = 0usize;
                    while total < buffer.len() {
                        match stream.read(&mut buffer[total..]) {
                            Ok(0) => break,
                            Ok(count) => {
                                total += count;
                                if buffer[..total].windows(4).any(|window| window == b"\r\n\r\n") {
                                    break;
                                }
                            }
                            Err(_) => break,
                        }
                    }
                    let request_text = String::from_utf8_lossy(&buffer[..total]);
                    let first_line = request_text.lines().next().unwrap_or("");
                    let path = first_line.split_whitespace().nth(1).unwrap_or("");
                    if !path.starts_with('/') {
                        continue;
                    }
                    let query = path.split_once('?').map(|(_, value)| value).unwrap_or("");
                    let params = parse_query(query);
                    if !params.contains_key("code") && !params.contains_key("error") {
                        let response = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                        let _ = stream.write_all(response.as_bytes());
                        let _ = stream.flush();
                        continue;
                    }
                    let failed = params.contains_key("error");
                    let body = if failed {
                        "<!doctype html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>登录未完成</title><style>html,body{height:100%;margin:0}body{display:flex;align-items:center;justify-content:center;background:#f5f6f8;color:#1c1e21;font-family:-apple-system,BlinkMacSystemFont,\"Segoe UI\",\"Microsoft YaHei\",sans-serif}.card{max-width:420px;padding:36px 40px;border-radius:18px;background:#fff;box-shadow:0 12px 40px rgba(15,23,42,.08);text-align:center}.mark{width:44px;height:44px;margin:0 auto 18px;border-radius:50%;background:#fde8e8;color:#d93025;display:flex;align-items:center;justify-content:center;font-size:22px;font-weight:700}h1{margin:0 0 10px;font-size:20px;font-weight:650}p{margin:0;font-size:13.5px;line-height:1.65;color:#6b7280}</style></head><body><div class=\"card\"><div class=\"mark\">!</div><h1>登录未完成</h1><p>微软账号授权已取消或未通过，请关闭此页面并返回 All Craft Launcher 重试。</p></div></body></html>"
                    } else {
                        "<!doctype html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>登录完成</title><style>html,body{height:100%;margin:0}body{display:flex;align-items:center;justify-content:center;background:#f5f6f8;color:#1c1e21;font-family:-apple-system,BlinkMacSystemFont,\"Segoe UI\",\"Microsoft YaHei\",sans-serif}.card{max-width:420px;padding:36px 40px;border-radius:18px;background:#fff;box-shadow:0 12px 40px rgba(15,23,42,.08);text-align:center}.mark{width:44px;height:44px;margin:0 auto 18px;border-radius:50%;background:#e6f4ea;color:#1e8e3e;display:flex;align-items:center;justify-content:center;font-size:22px;font-weight:700}h1{margin:0 0 10px;font-size:20px;font-weight:650}p{margin:0;font-size:13.5px;line-height:1.65;color:#6b7280}</style></head><body><div class=\"card\"><div class=\"mark\">✓</div><h1>登录完成</h1><p>微软账号授权已完成，请关闭此页面并返回 All Craft Launcher。</p></div></body></html>"
                    };
                    let response = format!(
                        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {}\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n{}",
                        body.len(),
                        body
                    );
                    let _ = stream.write_all(response.as_bytes());
                    let _ = stream.flush();
                    if let Ok(mut store) = browser_login_store().lock() {
                        if store.generation == generation {
                            if failed {
                                store.status = "failed".to_string();
                                store.message = params
                                    .get("error_description")
                                    .or_else(|| params.get("error"))
                                    .cloned()
                                    .unwrap_or_else(|| "微软账号授权未完成".to_string());
                            } else {
                                store.status = "callback".to_string();
                                store.code = params.get("code").cloned().unwrap_or_default();
                                store.state = params.get("state").cloned().unwrap_or_default();
                            }
                        }
                    }
                    return;
                }
                Err(error) if error.kind() == std::io::ErrorKind::WouldBlock => {
                    if Instant::now() > deadline {
                        if let Ok(mut store) = browser_login_store().lock() {
                            if store.generation == generation && store.status == "waiting" {
                                store.status = "expired".to_string();
                            }
                        }
                        return;
                    }
                    std::thread::sleep(Duration::from_millis(80));
                }
                Err(error) => {
                    if let Ok(mut store) = browser_login_store().lock() {
                        if store.generation == generation {
                            store.status = "failed".to_string();
                            store.message = format!("本地登录回调失败：{error}");
                        }
                    }
                    return;
                }
            }
        }
    });
    if let Some(data) = envelope.get_mut("data").and_then(Value::as_object_mut) {
        data.insert("browserOpened".to_string(), json!(opened));
    }
    Ok(envelope)
}

#[tauri::command]
async fn account_poll_authorization(app: tauri::AppHandle, request: Option<Value>) -> Result<Value, String> {
    let _ = request;
    let action = {
        let mut store = browser_login_store().lock().map_err(|_| "login store lock poisoned".to_string())?;
        match store.status.as_str() {
            "callback" | "exchanging" => {
                if store.status == "callback" {
                    store.status = "exchanging".to_string();
                    Some((true, store.code.clone(), store.state.clone()))
                } else {
                    Some((false, String::new(), String::new()))
                }
            }
            "waiting" | "starting" => {
                if store.expires_at.is_some_and(|deadline| Instant::now() > deadline) {
                    store.status = "expired".to_string();
                    return Ok(ok_envelope(json!({"status": "expired"})));
                }
                Some((false, String::new(), String::new()))
            }
            "linked" => {
                let payload = store.linked_payload.clone();
                return Ok(ok_envelope(if payload.is_null() { json!({"status": "linked"}) } else { payload }));
            }
            "expired" => return Ok(ok_envelope(json!({"status": "expired"}))),
            "failed" => return Ok(ok_envelope(json!({"status": "failed", "message": store.message}))),
            _ => return Ok(ok_envelope(json!({"status": "idle"}))),
        }
    };
    let Some((exchange, code, callback_state)) = action else {
        return Ok(ok_envelope(json!({"status": "pending"})));
    };
    if !exchange {
        return Ok(ok_envelope(json!({"status": "pending"})));
    }
    let envelope = run_core_blocking(
        app,
        acl_account_complete_authorization,
        Some(json!({"code": code, "state": callback_state})),
        false,
    )
    .await?;
    let mut store = browser_login_store().lock().map_err(|_| "login store lock poisoned".to_string())?;
    if envelope.get("ok").and_then(Value::as_bool) == Some(true) {
        store.status = "linked".to_string();
        store.linked_payload = envelope["data"].clone();
        return Ok(envelope);
    }
    let message = envelope["error"]["message"].as_str().unwrap_or("微软登录失败，请稍后重试").to_string();
    store.status = "failed".to_string();
    store.message = message.clone();
    Ok(ok_envelope(json!({"status": "failed", "message": message})))
}

#[tauri::command]
fn account_cancel_authorization(request: Option<Value>) -> Result<Value, String> {
    let _ = request;
    let generation = BROWSER_GENERATION.fetch_add(1, Ordering::SeqCst) + 1;
    let mut store = browser_login_store().lock().map_err(|_| "login store lock poisoned".to_string())?;
    store.generation = generation;
    store.status = "idle".to_string();
    store.message.clear();
    store.code.clear();
    store.state.clear();
    store.linked_payload = Value::Null;
    store.expires_at = None;
    Ok(ok_envelope(json!({"cancelled": true})))
}

#[tauri::command]
fn open_external_url(url: String) -> Result<bool, String> {
    let trimmed = url.trim();
    if trimmed != url || trimmed.chars().any(|ch| ch.is_control() || ch.is_whitespace()) {
        return Err("外部链接格式无效".to_string());
    }
    if !(trimmed.starts_with("https://") || trimmed.starts_with("http://")) {
        return Err("仅支持打开网页链接".to_string());
    }
    let host = trimmed
        .split("://")
        .nth(1)
        .and_then(|rest| rest.split(['/', ':', '?', '#']).next())
        .unwrap_or("");
    if host.is_empty() || host.starts_with('.') || host.ends_with('.') {
        return Err("外部链接格式无效".to_string());
    }
    launch_external_url(trimmed)
}


fn sanitize_update_version(version: &str) -> String {
    let cleaned: String = version
        .chars()
        .filter(|ch| ch.is_ascii_alphanumeric() || matches!(ch, '.' | '-' | '_'))
        .collect();
    if cleaned.is_empty() {
        "latest".to_string()
    } else {
        cleaned
    }
}

#[cfg(target_os = "windows")]
fn hidden_windows_console_command(program: &str) -> std::process::Command {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x08000000;
    let mut command = std::process::Command::new(program);
    command.creation_flags(CREATE_NO_WINDOW);
    command
}

#[cfg(target_os = "windows")]
fn windows_system_proxy() -> Option<String> {
    let output = hidden_windows_console_command("reg")
        .args([
            "query",
            r"HKCU\Software\Microsoft\Windows\CurrentVersion\Internet Settings",
        ])
        .output()
        .ok()?;
    if !output.status.success() {
        return None;
    }
    let text = String::from_utf8_lossy(&output.stdout);
    let enabled = text
        .lines()
        .find(|line| line.contains("ProxyEnable"))
        .map(|line| line.contains("0x1"))
        .unwrap_or(false);
    if !enabled {
        return None;
    }
    let server_line = text.lines().find(|line| line.contains("ProxyServer"))?;
    let raw = server_line.split_whitespace().last()?.trim();
    if raw.is_empty() {
        return None;
    }
    for part in raw.split(';') {
        let value = part.split('=').last().unwrap_or(part).trim();
        if part.trim().to_ascii_lowercase().starts_with("https=") {
            return Some(format!("http://{value}"));
        }
    }
    let first = raw.split(';').next()?.split('=').last()?.trim();
    if first.is_empty() {
        None
    } else if first.contains("://") {
        Some(first.to_string())
    } else {
        Some(format!("http://{first}"))
    }
}

fn verify_update_sha256(path: &std::path::Path, expected: &str) -> Result<(), String> {
    let expected = expected.trim().to_ascii_lowercase();
    if expected.is_empty() {
        return Ok(());
    }
    if expected.len() != 64 || !expected.chars().all(|ch| ch.is_ascii_hexdigit()) {
        return Err("更新包校验值格式无效".to_string());
    }
    let output = if cfg!(target_os = "windows") {
        #[cfg(target_os = "windows")]
        let mut command = hidden_windows_console_command("certutil");
        #[cfg(not(target_os = "windows"))]
        let mut command = std::process::Command::new("certutil");
        command
            .args(["-hashfile", path.to_string_lossy().as_ref(), "SHA256"])
            .output()
    } else if cfg!(target_os = "macos") {
        std::process::Command::new("shasum")
            .args(["-a", "256", path.to_string_lossy().as_ref()])
            .output()
    } else {
        std::process::Command::new("sha256sum")
            .arg(path)
            .output()
    }
    .map_err(|error| format!("无法校验更新包：{error}"))?;
    if !output.status.success() {
        return Err("无法校验更新包完整性".to_string());
    }
    let text = String::from_utf8_lossy(&output.stdout).to_ascii_lowercase();
    let actual = text
        .split(|ch: char| !ch.is_ascii_hexdigit())
        .filter(|part| part.len() == 64)
        .next()
        .unwrap_or("");
    if actual != expected {
        return Err("更新包校验失败，文件可能已损坏，请重试".to_string());
    }
    Ok(())
}

#[tauri::command]
async fn http_get_text(url: String) -> Result<Value, String> {
    let trimmed = url.trim().to_string();
    if !(trimmed.starts_with("https://") || trimmed.starts_with("http://")) {
        return Err("更新源地址无效".to_string());
    }
    tauri::async_runtime::spawn_blocking(move || {
        let dir = std::env::temp_dir().join("ACL-updates");
        let _ = std::fs::create_dir_all(&dir);
        let body_path = dir.join(format!("http-{}.txt", std::process::id()));
        let _ = std::fs::remove_file(&body_path);
        let mut command = std::process::Command::new("curl");
        command
            .arg("-L")
            .arg("--silent")
            .arg("--show-error")
            .arg("--connect-timeout")
            .arg("8")
            .arg("--max-time")
            .arg("14")
            .arg("--output")
            .arg(&body_path)
            .arg("--write-out")
            .arg("%{http_code}")
            .arg(&trimmed);
        #[cfg(target_os = "windows")]
        {
            use std::os::windows::process::CommandExt;
            const CREATE_NO_WINDOW: u32 = 0x08000000;
            command.creation_flags(CREATE_NO_WINDOW);
            if let Some(proxy) = windows_system_proxy() {
                command.arg("--proxy").arg(proxy);
            }
        }
        let output = command
            .output()
            .map_err(|error| format!("无法启动网络请求：{error}"))?;
        let status_text = String::from_utf8_lossy(&output.stdout).trim().to_string();
        let status = status_text.parse::<u16>().unwrap_or(0);
        let body = std::fs::read_to_string(&body_path).unwrap_or_default();
        let _ = std::fs::remove_file(&body_path);
        if !output.status.success() && status == 0 {
            let stderr = String::from_utf8_lossy(&output.stderr).trim().to_string();
            return Err(if stderr.is_empty() { "网络请求失败".to_string() } else { stderr });
        }
        Ok(json!({ "status": status, "body": body }))
    })
    .await
    .map_err(|error| format!("网络请求任务异常：{error}"))?
}

#[tauri::command]
async fn download_app_update(url: String, version: String, sha256: Option<String>) -> Result<String, String> {
    let trimmed = url.trim().to_string();
    if !(trimmed.starts_with("https://") || trimmed.starts_with("http://")) {
        return Err("更新包地址无效".to_string());
    }
    tauri::async_runtime::spawn_blocking(move || {
        use std::path::PathBuf;
        let dir = std::env::temp_dir().join("ACL-updates");
        std::fs::create_dir_all(&dir).map_err(|error| format!("无法创建更新缓存目录：{error}"))?;
        let safe_version = sanitize_update_version(&version);
        let extension = if cfg!(target_os = "windows") {
            ".exe"
        } else if cfg!(target_os = "macos") {
            ".zip"
        } else {
            ""
        };
        let target: PathBuf = dir.join(format!("ACL-{safe_version}{extension}"));
        if target.exists() {
            let _ = std::fs::remove_file(&target);
        }
        let mut command = std::process::Command::new("curl");
        command
            .arg("-L")
            .arg("--fail")
            .arg("--silent")
            .arg("--show-error")
            .arg("--retry")
            .arg("3")
            .arg("--retry-delay")
            .arg("2")
            .arg("--connect-timeout")
            .arg("20")
            .arg("--max-time")
            .arg("1800")
            .arg("-o")
            .arg(&target)
            .arg(&trimmed);
        #[cfg(target_os = "windows")]
        {
            use std::os::windows::process::CommandExt;
            const CREATE_NO_WINDOW: u32 = 0x08000000;
            command.creation_flags(CREATE_NO_WINDOW);
            if let Some(proxy) = windows_system_proxy() {
                command.arg("--proxy").arg(proxy);
            }
        }
        let output = command
            .output()
            .map_err(|error| format!("无法启动下载程序：{error}"))?;
        if !output.status.success() {
            let stderr = String::from_utf8_lossy(&output.stderr).trim().to_string();
            let _ = std::fs::remove_file(&target);
            return Err(if stderr.is_empty() {
                "下载更新失败，请检查网络后重试".to_string()
            } else {
                format!("下载更新失败：{stderr}")
            });
        }
        let size = std::fs::metadata(&target).map(|meta| meta.len()).unwrap_or(0);
        if size == 0 {
            let _ = std::fs::remove_file(&target);
            return Err("下载的更新包为空，请重试".to_string());
        }
        if let Some(expected) = sha256.as_deref() {
            if let Err(error) = verify_update_sha256(&target, expected) {
                let _ = std::fs::remove_file(&target);
                return Err(error);
            }
        }
        Ok(target.to_string_lossy().into_owned())
    })
    .await
    .map_err(|error| format!("更新下载任务异常：{error}"))?
}

#[cfg(target_os = "macos")]
fn copy_directory_all(source: &std::path::Path, target: &std::path::Path) -> Result<(), String> {
    std::fs::create_dir_all(target).map_err(|error| format!("无法创建应用目录：{error}"))?;
    for entry in std::fs::read_dir(source).map_err(|error| format!("无法读取更新内容：{error}"))? {
        let entry = entry.map_err(|error| format!("无法读取更新内容：{error}"))?;
        let path = entry.path();
        let destination = target.join(entry.file_name());
        if path.is_dir() {
            copy_directory_all(&path, &destination)?;
        } else {
            std::fs::copy(&path, &destination).map_err(|error| format!("无法写入更新文件：{error}"))?;
        }
    }
    Ok(())
}

#[tauri::command]
fn install_app_update(app: tauri::AppHandle, path: String) -> Result<(), String> {
    let path = std::path::PathBuf::from(path);
    if !path.is_file() {
        return Err("更新包不存在，请重新下载".to_string());
    }
    #[cfg(target_os = "windows")]
    {
        use std::os::windows::process::CommandExt;
        const DETACHED_PROCESS: u32 = 0x00000008;
        // Replace the launcher entry file in place when running from the Windows
        // SFX build, so the desktop shortcut and portable data root stay the same.
        let mut launch_path = path.clone();
        if let Ok(sfx_raw) = std::env::var("ACL_SFX_PATH") {
            let sfx_path = std::path::PathBuf::from(sfx_raw.trim());
            if !sfx_raw.trim().is_empty() && sfx_path != path {
                let staged = sfx_path.with_file_name(format!(".acl-update-{}.exe", std::process::id()));
                if std::fs::copy(&path, &staged).is_ok() {
                    if std::fs::copy(&staged, &sfx_path).is_ok() {
                        launch_path = sfx_path.clone();
                    }
                    let _ = std::fs::remove_file(&staged);
                }
                if launch_path == path {
                    if let Some(parent) = sfx_path.parent() {
                        let fallback = parent.join(format!("ACL-update-{}.exe", std::process::id()));
                        if std::fs::copy(&path, &fallback).is_ok() {
                            launch_path = fallback;
                        }
                    }
                }
            }
        }
        let mut command = std::process::Command::new(&launch_path);
        command.creation_flags(DETACHED_PROCESS);
        // The updated entry stays in the same folder, so the SFX root and all
        // portable data remain in that folder without carrying an old path over.
        if let Some(parent) = launch_path.parent() {
            command.current_dir(parent);
        }
        command
            .spawn()
            .map_err(|error| format!("无法启动更新安装程序：{error}"))?;
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(350));
            app.exit(0);
        });
        return Ok(());
    }
    #[cfg(target_os = "linux")]
    {
        use std::os::unix::fs::PermissionsExt;
        let current = std::env::current_exe().map_err(|error| format!("无法定位当前程序：{error}"))?;
        let staged = current.with_file_name(format!(
            ".acl-update-{}",
            std::process::id()
        ));
        let mut launched_path = path.clone();
        if std::fs::copy(&path, &staged).is_ok() {
            let _ = std::fs::set_permissions(&staged, std::fs::Permissions::from_mode(0o755));
            if std::fs::rename(&staged, &current).is_ok() {
                launched_path = current;
            } else {
                let _ = std::fs::remove_file(&staged);
            }
        }
        if launched_path == path {
            std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o755))
                .map_err(|error| format!("无法设置更新包权限：{error}"))?;
        }
        std::process::Command::new(&launched_path)
            .spawn()
            .map_err(|error| format!("无法启动新版本：{error}"))?;
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(250));
            app.exit(0);
        });
        return Ok(());
    }
    #[cfg(target_os = "macos")]
    {
        let current = std::env::current_exe().map_err(|error| format!("无法定位当前程序：{error}"))?;
        let bundle = current
            .ancestors()
            .find(|item| item.extension().and_then(|ext| ext.to_str()) == Some("app"))
            .map(|item| item.to_path_buf())
            .ok_or_else(|| "无法定位当前应用包".to_string())?;
        let extract_dir = std::env::temp_dir().join(format!("ACL-update-{}", sanitize_update_version(&app.package_info().version.to_string())));
        let _ = std::fs::remove_dir_all(&extract_dir);
        std::fs::create_dir_all(&extract_dir).map_err(|error| format!("无法创建更新目录：{error}"))?;
        let status = std::process::Command::new("unzip")
            .arg("-q")
            .arg(&path)
            .arg("-d")
            .arg(&extract_dir)
            .status()
            .map_err(|error| format!("无法解压更新包：{error}"))?;
        if !status.success() {
            return Err("更新包解压失败，请重新下载".to_string());
        }
        let mut extracted_app = None;
        for entry in std::fs::read_dir(&extract_dir).map_err(|error| format!("无法读取更新内容：{error}"))? {
            let entry = entry.map_err(|error| format!("无法读取更新内容：{error}"))?;
            if entry.path().extension().and_then(|ext| ext.to_str()) == Some("app") {
                extracted_app = Some(entry.path());
                break;
            }
        }
        let extracted_app = extracted_app.ok_or_else(|| "更新包内未找到应用程序".to_string())?;
        let mut launch_target = extracted_app.clone();
        if let Some(parent) = bundle.parent() {
            if std::fs::create_dir_all(parent).is_ok() {
                let backup = parent.join(format!(".ACL-old-{}", std::process::id()));
                let moved_old = !bundle.exists() || std::fs::rename(&bundle, &backup).is_ok();
                if moved_old && copy_directory_all(&extracted_app, &bundle).is_ok() {
                    launch_target = bundle.clone();
                    // Keep existing accounts/config/skins when the app bundle is replaced.
                    let old_data = backup.join("Contents").join("MacOS").join("ACL");
                    let new_data = bundle.join("Contents").join("MacOS").join("ACL");
                    if old_data.is_dir() && !new_data.exists() {
                        let _ = copy_directory_all(&old_data, &new_data);
                    }
                    let _ = std::fs::remove_dir_all(&backup);
                } else if moved_old {
                    let _ = std::fs::remove_dir_all(&bundle);
                    let _ = std::fs::rename(&backup, &bundle);
                }
            }
        }
        if launch_target == extracted_app {
            let home = std::env::var("HOME").unwrap_or_default();
            let fallback_dir = std::path::PathBuf::from(home).join("Applications");
            let _ = std::fs::create_dir_all(&fallback_dir);
            let fallback_app = fallback_dir.join("All craft launcher.app");
            let _ = std::fs::remove_dir_all(&fallback_app);
            if copy_directory_all(&extracted_app, &fallback_app).is_ok() {
                launch_target = fallback_app;
            }
        }
        let previous_root = resolve_data_root();
        let fallback_binary = launch_target.join("Contents").join("MacOS").join("all-craft-launcher");
        if launch_target != bundle && fallback_binary.is_file() {
            std::process::Command::new(&fallback_binary)
                .env("ACL_HOME", &previous_root)
                .spawn()
                .map_err(|error| format!("无法启动新版本：{error}"))?;
        } else {
            std::process::Command::new("open")
                .arg("-n")
                .arg(&launch_target)
                .spawn()
                .map_err(|error| format!("无法启动新版本：{error}"))?;
        }
        std::thread::spawn(move || {
            std::thread::sleep(Duration::from_millis(300));
            app.exit(0);
        });
        return Ok(());
    }
    #[allow(unreachable_code)]
    Err("当前平台不支持应用内更新".to_string())
}

static LAUNCHER_LANGUAGE: OnceLock<Mutex<String>> = OnceLock::new();

fn wallpaper_file_path() -> Result<std::path::PathBuf, String> {
    let root = resolve_data_root();
    Ok(std::path::PathBuf::from(root).join("ACL").join("wallpaper.dat"))
}

#[tauri::command]
fn wallpaper_load() -> Result<Option<String>, String> {
    let path = wallpaper_file_path()?;
    match std::fs::read_to_string(&path) {
        Ok(text) => {
            let trimmed = text.trim();
            if trimmed.starts_with("data:image/") && trimmed.len() <= 8 * 1024 * 1024 {
                Ok(Some(trimmed.to_string()))
            } else {
                Ok(None)
            }
        }
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => Ok(None),
        Err(error) => Err(format!("failed to read wallpaper: {error}")),
    }
}

#[tauri::command]
fn wallpaper_save(data: String) -> Result<bool, String> {
    let trimmed = data.trim();
    if !(trimmed.starts_with("data:image/png;base64,")
        || trimmed.starts_with("data:image/jpeg;base64,")
        || trimmed.starts_with("data:image/jpg;base64,")
        || trimmed.starts_with("data:image/webp;base64,"))
    {
        return Err("unsupported wallpaper data".to_string());
    }
    if trimmed.len() > 8 * 1024 * 1024 {
        return Err("wallpaper image is too large".to_string());
    }
    let path = wallpaper_file_path()?;
    if let Some(parent) = path.parent() {
        std::fs::create_dir_all(parent).map_err(|error| format!("failed to create data folder: {error}"))?;
    }
    let temp = path.with_extension("dat.tmp");
    std::fs::write(&temp, trimmed.as_bytes()).map_err(|error| format!("failed to write wallpaper: {error}"))?;
    if path.exists() {
        let _ = std::fs::remove_file(&path);
    }
    std::fs::rename(&temp, &path).map_err(|error| format!("failed to save wallpaper: {error}"))?;
    Ok(true)
}

#[tauri::command]
fn wallpaper_clear() -> Result<bool, String> {
    let path = wallpaper_file_path()?;
    match std::fs::remove_file(&path) {
        Ok(()) => Ok(true),
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => Ok(true),
        Err(error) => Err(format!("failed to clear wallpaper: {error}")),
    }
}

#[tauri::command]
async fn open_directory(app: tauri::AppHandle, path: String) -> Result<bool, String> {
    let bootstrap = run_core_blocking(app, acl_bootstrap, Some(json!({})), false).await?;
    let target = std::path::Path::new(&path);
    let safe_path = target
        .components()
        .all(|part| matches!(part, std::path::Component::Prefix(_) | std::path::Component::RootDir | std::path::Component::Normal(_)));
    let allowed = safe_path
        && bootstrap["data"]["dirs"]
            .as_array()
            .map(|dirs| {
                dirs.iter().any(|dir| {
                    dir.get("path")
                        .and_then(Value::as_str)
                        .map(|root| target.starts_with(std::path::Path::new(root)))
                        .unwrap_or(false)
                })
            })
            .unwrap_or(false);
    if !allowed {
        return Err("只能打开启动器管理的目录".to_string());
    }
    let mut command = if cfg!(target_os = "windows") {
        let mut command = std::process::Command::new("explorer");
        command.arg(&path);
        command
    } else if cfg!(target_os = "macos") {
        let mut command = std::process::Command::new("open");
        command.arg(&path);
        command
    } else {
        let mut command = std::process::Command::new("xdg-open");
        command.arg(&path);
        command
    };
    command.spawn().map_err(|error| format!("无法打开目录：{error}"))?;
    Ok(true)
}

#[cfg(target_os = "windows")]
mod windows_picker {
    use std::ffi::c_void;
    use windows::core::{PCWSTR, PWSTR};
    use windows::Win32::Foundation::HWND;
    use windows::Win32::System::Com::{
        CoCreateInstance, CoInitializeEx, CoTaskMemFree, CoUninitialize, CLSCTX_ALL,
        COINIT_APARTMENTTHREADED, COINIT_DISABLE_OLE1DDE,
    };
    use windows::Win32::UI::Shell::Common::COMDLG_FILTERSPEC;
    use windows::Win32::UI::Shell::{
        FileOpenDialog, IFileOpenDialog, FOS_ALLOWMULTISELECT, FOS_FILEMUSTEXIST, FOS_FORCEFILESYSTEM,
        FOS_PATHMUSTEXIST, FOS_PICKFOLDERS, SIGDN_FILESYSPATH,
    };
    use windows::Win32::UI::WindowsAndMessaging::GetForegroundWindow;

    fn wide(value: &str) -> Vec<u16> {
        value.encode_utf16().chain(std::iter::once(0)).collect()
    }

    fn cancelled_error(error: &windows::core::Error) -> bool {
        error.code().0 == 0x800704C7u32 as i32
    }

    fn describe(error: windows::core::Error) -> String {
        format!("无法打开系统文件选择器：{}", error)
    }

    pub fn pick_files(title: String, extensions: Vec<String>, allow_multiple: bool) -> Result<Vec<String>, String> {
        let (sender, receiver) = std::sync::mpsc::channel();
        std::thread::spawn(move || {
            let _ = sender.send(pick_files_inner(&title, &extensions, allow_multiple));
        });
        receiver.recv().map_err(|_| "无法打开系统文件选择器".to_string())?
    }

    fn pick_files_inner(title: &str, extensions: &[String], allow_multiple: bool) -> Result<Vec<String>, String> {
        unsafe {
            let init = CoInitializeEx(None, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            if init.is_err() {
                return Err("无法初始化系统文件选择器".to_string());
            }
            let result = (|| -> Result<Vec<String>, String> {
                let dialog: IFileOpenDialog = CoCreateInstance(&FileOpenDialog, None, CLSCTX_ALL).map_err(describe)?;
                let title_wide = wide(title);
                dialog.SetTitle(PCWSTR(title_wide.as_ptr())).map_err(describe)?;
                if !extensions.is_empty() {
                    let patterns = extensions.iter().map(|item| format!("*.{item}")).collect::<Vec<_>>().join(";");
                    let label = wide("支持的资源文件");
                    let spec = wide(&patterns);
                    let all_label = wide("所有文件");
                    let all_spec = wide("*.*");
                    let filters = [
                        COMDLG_FILTERSPEC { pszName: PCWSTR(label.as_ptr()), pszSpec: PCWSTR(spec.as_ptr()) },
                        COMDLG_FILTERSPEC { pszName: PCWSTR(all_label.as_ptr()), pszSpec: PCWSTR(all_spec.as_ptr()) },
                    ];
                    dialog.SetFileTypes(&filters).map_err(describe)?;
                    let _ = dialog.SetFileTypeIndex(1);
                }
                let mut options = dialog.GetOptions().map_err(describe)?;
                options |= FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST;
                if allow_multiple {
                    options |= FOS_ALLOWMULTISELECT;
                }
                dialog.SetOptions(options).map_err(describe)?;
                let owner = GetForegroundWindow();
                let owner = if owner.0.is_null() { None } else { Some(owner) };
                match dialog.Show(owner) {
                    Ok(()) => {}
                    Err(error) if cancelled_error(&error) => return Ok(Vec::new()),
                    Err(error) => return Err(describe(error)),
                }
                let items = dialog.GetResults().map_err(describe)?;
                items_to_paths(&items)
            })();
            CoUninitialize();
            result
        }
    }

    fn items_to_paths(items: &windows::Win32::UI::Shell::IShellItemArray) -> Result<Vec<String>, String> {
        unsafe {
            let mut paths = Vec::new();
            let count = items.GetCount().map_err(describe)?;
            for index in 0..count {
                let item = items.GetItemAt(index).map_err(describe)?;
                let name: PWSTR = item.GetDisplayName(SIGDN_FILESYSPATH).map_err(describe)?;
                if name.0.is_null() {
                    continue;
                }
                let path = name.to_string().unwrap_or_default();
                CoTaskMemFree(Some(name.0 as *const c_void));
                if !path.is_empty() {
                    paths.push(path);
                }
            }
            Ok(paths)
        }
    }

    pub fn pick_directory(title: String) -> Result<Option<String>, String> {
        let (sender, receiver) = std::sync::mpsc::channel();
        std::thread::spawn(move || {
            let _ = sender.send(pick_directory_inner(&title));
        });
        receiver.recv().map_err(|_| "无法打开系统目录选择器".to_string())?
    }

    fn pick_directory_inner(title: &str) -> Result<Option<String>, String> {
        unsafe {
            let init = CoInitializeEx(None, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            if init.is_err() {
                return Err("无法初始化系统目录选择器".to_string());
            }
            let result = (|| -> Result<Option<String>, String> {
                let dialog: IFileOpenDialog = CoCreateInstance(&FileOpenDialog, None, CLSCTX_ALL).map_err(describe)?;
                let title_wide = wide(title);
                dialog.SetTitle(PCWSTR(title_wide.as_ptr())).map_err(describe)?;
                let mut options = dialog.GetOptions().map_err(describe)?;
                options |= FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST;
                dialog.SetOptions(options).map_err(describe)?;
                let owner: HWND = GetForegroundWindow();
                let owner = if owner.0.is_null() { None } else { Some(owner) };
                match dialog.Show(owner) {
                    Ok(()) => {}
                    Err(error) if cancelled_error(&error) => return Ok(None),
                    Err(error) => return Err(describe(error)),
                }
                let items = dialog.GetResults().map_err(describe)?;
                Ok(items_to_paths(&items)?.into_iter().next())
            })();
            CoUninitialize();
            result
        }
    }
}

fn pick_files_blocking(title: Option<String>, extensions: Option<Vec<String>>, multiple: Option<bool>) -> Result<Vec<String>, String> {
    let prompt = title.unwrap_or_else(|| "选择文件".to_string());
    let allow_multiple = multiple.unwrap_or(true);
    let exts: Vec<String> = extensions
        .unwrap_or_default()
        .into_iter()
        .map(|item| item.trim().trim_start_matches('.').to_lowercase())
        .filter(|item| !item.is_empty() && item.chars().all(|ch| ch.is_ascii_alphanumeric()))
        .collect();
    let patterns = if exts.is_empty() {
        "*.*".to_string()
    } else {
        exts.iter().map(|ext| format!("*.{ext}")).collect::<Vec<_>>().join(";")
    };
    #[cfg(target_os = "windows")]
    {
        let _ = &patterns;
        return windows_picker::pick_files(prompt, exts, allow_multiple);
    }
    #[cfg(target_os = "macos")]
    {
        let escaped = prompt.replace('\\', "\\\\").replace('"', "\\\"");
        let type_clause = if exts.is_empty() {
            String::new()
        } else {
            let list = exts.iter().map(|ext| format!("\"{ext}\"")).collect::<Vec<_>>().join(", ");
            format!(" of type {{{list}}}")
        };
        let multi_clause = if allow_multiple { " with multiple selections allowed" } else { "" };
        let script = format!(
            "set picked to choose file with prompt \"{escaped}\"{type_clause}{multi_clause}\nset out to \"\"\nrepeat with f in picked\nset out to out & (POSIX path of f) & linefeed\nend repeat\nreturn out"
        );
        let output = std::process::Command::new("osascript").args(["-e", &script]).output();
        let output = match output {
            Ok(value) => value,
            Err(error) => return Err(format!("无法打开文件选择器：{error}")),
        };
        if !output.status.success() {
            return Ok(Vec::new());
        }
        let text = String::from_utf8_lossy(&output.stdout);
        return Ok(text.lines().map(|line| line.trim().to_string()).filter(|line| !line.is_empty()).collect());
    }
    #[cfg(target_os = "linux")]
    {
        let mut zenity_args: Vec<String> = vec!["--file-selection".into(), format!("--title={prompt}")];
        if allow_multiple {
            zenity_args.push("--multiple".into());
            zenity_args.push("--separator=\n".into());
        }
        if !exts.is_empty() {
            let human = exts.iter().map(|ext| format!("*.{ext}")).collect::<Vec<_>>().join(" ");
            zenity_args.push(format!("--file-filter={human} | {human}"));
        }
        let candidates: Vec<(&str, Vec<String>)> = vec![
            ("zenity", zenity_args),
            ("kdialog", {
                let mut args = vec!["--getopenfilename".to_string(), ".".to_string(), patterns.clone()];
                if allow_multiple {
                    args.push("--multiple".into());
                    args.push("--separate-output".into());
                }
                args
            }),
            ("yad", {
                let mut args = vec!["--file-selection".to_string(), format!("--title={prompt}")];
                if allow_multiple {
                    args.push("--multiple".into());
                    args.push("--separator=\n".into());
                }
                args
            }),
        ];
        for (program, args) in candidates {
            match std::process::Command::new(program).args(&args).output() {
                Ok(output) => {
                    if output.status.success() {
                        let text = String::from_utf8_lossy(&output.stdout);
                        return Ok(text.lines().map(|line| line.trim().to_string()).filter(|line| !line.is_empty()).collect());
                    }
                    return Ok(Vec::new());
                }
                Err(error) if error.kind() == std::io::ErrorKind::NotFound => continue,
                Err(error) => return Err(format!("无法打开文件选择器：{error}")),
            }
        }
        Err("当前系统缺少文件选择对话框组件".to_string())
    }
}

#[tauri::command]
async fn pick_files(title: Option<String>, extensions: Option<Vec<String>>, multiple: Option<bool>) -> Result<Vec<String>, String> {
    tauri::async_runtime::spawn_blocking(move || pick_files_blocking(title, extensions, multiple))
        .await
        .map_err(|error| format!("无法打开文件选择器：{error}"))?
}

fn pick_directory_blocking(title: Option<String>) -> Result<Option<String>, String> {
    let prompt = title.unwrap_or_else(|| "选择文件夹".to_string());
    #[cfg(target_os = "windows")]
    {
        return windows_picker::pick_directory(prompt);
    }
    #[cfg(target_os = "macos")]
    {
        let escaped = prompt.replace('\\', "\\\\").replace('"', "\\\"");
        let script = format!("POSIX path of (choose folder with prompt \"{escaped}\")");
        let output = std::process::Command::new("osascript").args(["-e", &script]).output();
        let output = match output {
            Ok(value) => value,
            Err(error) => return Err(format!("无法打开目录选择器：{error}")),
        };
        if !output.status.success() {
            return Ok(None);
        }
        let selected = String::from_utf8_lossy(&output.stdout).trim().to_string();
        return Ok(if selected.is_empty() { None } else { Some(selected) });
    }
    #[cfg(target_os = "linux")]
    {
        let candidates: [(&str, Vec<String>); 4] = [
            ("zenity", vec!["--file-selection".into(), "--directory".into(), format!("--title={prompt}")]),
            ("kdialog", vec!["--getexistingdirectory".into(), ".".into()]),
            ("qarma", vec!["--directory".into(), "--title".into(), prompt.clone()]),
            ("yad", vec!["--file-selection".into(), "--directory".into(), "--title".into(), prompt.clone()]),
        ];
        for (program, args) in candidates {
            match std::process::Command::new(program).args(&args).output() {
                Ok(output) => {
                    if output.status.success() {
                        let selected = String::from_utf8_lossy(&output.stdout).trim().to_string();
                        if !selected.is_empty() {
                            return Ok(Some(selected));
                        }
                    }
                    return Ok(None);
                }
                Err(error) if error.kind() == std::io::ErrorKind::NotFound => continue,
                Err(error) => return Err(format!("无法打开目录选择器：{error}")),
            }
        }
        return Err("未找到系统目录选择器，请手动输入路径".to_string());
    }
}

#[tauri::command]
async fn pick_directory(title: Option<String>) -> Result<Option<String>, String> {
    tauri::async_runtime::spawn_blocking(move || pick_directory_blocking(title))
        .await
        .map_err(|error| format!("无法打开目录选择器：{error}"))?
}

#[tauri::command]
fn abi_version() -> u32 {
    unsafe { acl_abi_version() }
}

static MINIMIZE_ON_CLOSE: AtomicBool = AtomicBool::new(true);
static FORCE_QUITTING: AtomicBool = AtomicBool::new(false);
static FRONTEND_READY: AtomicBool = AtomicBool::new(false);

#[tauri::command]
fn set_minimize_on_close(enabled: bool) {
    MINIMIZE_ON_CLOSE.store(enabled, Ordering::SeqCst);
}

#[tauri::command]
fn force_quit(app: tauri::AppHandle) {
    FORCE_QUITTING.store(true, Ordering::SeqCst);
    app.exit(0);
}

#[cfg(target_os = "windows")]
extern "system" {
    #[link_name = "GetWindowLongPtrW"]
    fn get_window_long_ptr_w(hwnd: isize, index: i32) -> isize;
    #[link_name = "SetWindowLongPtrW"]
    fn set_window_long_ptr_w(hwnd: isize, index: i32, value: isize) -> isize;
    #[link_name = "SetWindowPos"]
    fn set_window_pos(hwnd: isize, insert_after: isize, x: i32, y: i32, cx: i32, cy: i32, flags: u32) -> i32;
}

#[cfg(target_os = "windows")]
fn ensure_taskbar_style(window: &tauri::WebviewWindow) {
    if let Ok(hwnd) = window.hwnd() {
        let handle = hwnd.0 as isize;
        unsafe {
            let style = get_window_long_ptr_w(handle, -20);
            let updated = (style & !0x80) | 0x40000;
            if updated != style {
                set_window_long_ptr_w(handle, -20, updated);
            }
            set_window_pos(handle, 0, 0, 0, 0, 0, 0x0037);
        }
    }
}

#[cfg(not(target_os = "windows"))]
fn ensure_taskbar_style(_window: &tauri::WebviewWindow) {}

#[tauri::command]
fn window_minimize(app: tauri::AppHandle) {
    if let Some(window) = app.get_webview_window("main") {
        let _ = window.set_skip_taskbar(false);
        ensure_taskbar_style(&window);
        let _ = window.minimize();
    }
}

#[tauri::command]
fn window_toggle_maximize(app: tauri::AppHandle) {
    if let Some(window) = app.get_webview_window("main") {
        let maximized = window.is_maximized().unwrap_or(false);
        if maximized {
            let _ = window.unmaximize();
        } else {
            let _ = window.maximize();
        }
    }
}

#[tauri::command]
fn window_close(app: tauri::AppHandle) {
    if let Some(window) = app.get_webview_window("main") {
        let _ = window.close();
    }
}

#[tauri::command]
fn present_main_window(app: tauri::AppHandle) {
    show_main_window(&app);
}

static SPLASH_STARTED: OnceLock<Instant> = OnceLock::new();
static MAIN_SHOW_SCHEDULED: AtomicBool = AtomicBool::new(false);
const SPLASH_MIN_VISIBLE: Duration = Duration::from_millis(850);

#[tauri::command]
fn app_ready(app: tauri::AppHandle) {
    FRONTEND_READY.store(true, Ordering::SeqCst);
    let elapsed = SPLASH_STARTED
        .get()
        .map(|started| started.elapsed())
        .unwrap_or(Duration::ZERO);
    if elapsed >= SPLASH_MIN_VISIBLE {
        show_main_window(&app);
        return;
    }
    if MAIN_SHOW_SCHEDULED
        .compare_exchange(false, true, Ordering::SeqCst, Ordering::SeqCst)
        .is_err()
    {
        return;
    }
    let delay = SPLASH_MIN_VISIBLE - elapsed;
    std::thread::spawn(move || {
        std::thread::sleep(delay);
        let handle = app.clone();
        let runner = app.clone();
        let _ = runner.run_on_main_thread(move || {
            show_main_window(&handle);
        });
    });
}

fn show_main_window(app: &tauri::AppHandle) {
    if let Some(window) = app.get_webview_window("main") {
        let _ = window.set_skip_taskbar(false);
        ensure_taskbar_style(&window);
        let _ = window.set_always_on_top(false);
        let _ = window.show();
        let _ = window.unminimize();
        let _ = window.set_focus();
    }
    if let Some(splash) = app.get_webview_window("splash") {
        let _ = splash.close();
    }
}

fn tray_labels(language: &str) -> (&'static str, &'static str) {
    match language {
        "en_us" => ("Open", "Quit"),
        "zh_tw" => ("開啟", "結束"),
        _ => ("打开", "退出"),
    }
}

fn build_tray_menu<R: tauri::Runtime, M: Manager<R>>(manager: &M, language: &str) -> tauri::Result<Menu<R>> {
    let (open_label, quit_label) = tray_labels(language);
    let open_item = MenuItem::with_id(manager, "acl-open", open_label, true, None::<&str>)?;
    let quit_item = MenuItem::with_id(manager, "acl-quit", quit_label, true, None::<&str>)?;
    Menu::with_items(manager, &[&open_item, &quit_item])
}

#[tauri::command]
fn set_tray_language(app: tauri::AppHandle, language: String) {
    if let Ok(mut stored) = LAUNCHER_LANGUAGE
        .get_or_init(|| Mutex::new("zh_cn".to_string()))
        .lock()
    {
        *stored = language.clone();
    }
    if let Some(tray) = app.tray_by_id("acl-tray") {
        if let Ok(menu) = build_tray_menu(&app, &language) {
            let _ = tray.set_menu(Some(menu));
        }
    }
}

#[cfg(target_os = "windows")]
fn apply_windows_corner_radius(window: &tauri::WebviewWindow) {
    #[link(name = "dwmapi")]
    unsafe extern "system" {
        fn DwmSetWindowAttribute(
            hwnd: *mut c_void,
            attribute: u32,
            value: *const c_void,
            size: u32,
        ) -> i32;
    }
    #[link(name = "gdi32")]
    unsafe extern "system" {
        fn CreateRoundRectRgn(
            left: i32,
            top: i32,
            right: i32,
            bottom: i32,
            width_ellipse: i32,
            height_ellipse: i32,
        ) -> *mut c_void;
        fn DeleteObject(object: *mut c_void) -> i32;
    }
    #[link(name = "user32")]
    unsafe extern "system" {
        fn SetWindowRgn(hwnd: *mut c_void, region: *mut c_void, redraw: i32) -> i32;
        fn GetWindowRect(hwnd: *mut c_void, rect: *mut [i32; 4]) -> i32;
        fn GetClientRect(hwnd: *mut c_void, rect: *mut [i32; 4]) -> i32;
        fn ClientToScreen(hwnd: *mut c_void, point: *mut [i32; 2]) -> i32;
        fn IsZoomed(hwnd: *mut c_void) -> i32;
        fn GetDpiForWindow(hwnd: *mut c_void) -> u32;
    }
    const DWMWA_WINDOW_CORNER_PREFERENCE: u32 = 33;
    const DWMWCP_ROUND: i32 = 2;
    let Ok(window_handle) = window.hwnd() else {
        return;
    };
    let hwnd = window_handle.0 as *mut c_void;
    let size = std::mem::size_of::<i32>() as u32;
    let preference = DWMWCP_ROUND;
    let dwm_result = unsafe {
        DwmSetWindowAttribute(
            hwnd,
            DWMWA_WINDOW_CORNER_PREFERENCE,
            &preference as *const i32 as *const c_void,
            size,
        )
    };
    let _ = dwm_result;
    if unsafe { IsZoomed(hwnd) } != 0 {
        unsafe { SetWindowRgn(hwnd, ptr::null_mut(), 1) };
        return;
    }
    let mut window_rect = [0i32; 4];
    let mut client_rect = [0i32; 4];
    if unsafe { GetWindowRect(hwnd, &mut window_rect) } == 0 {
        return;
    }
    if unsafe { GetClientRect(hwnd, &mut client_rect) } == 0 {
        return;
    }
    let mut client_origin = [0i32; 2];
    unsafe { ClientToScreen(hwnd, &mut client_origin) };
    let offset_x = client_origin[0] - window_rect[0];
    let offset_y = client_origin[1] - window_rect[1];
    let width = client_rect[2] - client_rect[0];
    let height = client_rect[3] - client_rect[1];
    if width <= 4 || height <= 4 {
        return;
    }
    let dpi = unsafe { GetDpiForWindow(hwnd) };
    let scale = if dpi == 0 { 1.0 } else { dpi as f64 / 96.0 };
    let radius = ((10.0 * scale).round() as i32).clamp(6, 18);
    let region = unsafe {
        CreateRoundRectRgn(
            offset_x,
            offset_y,
            offset_x + width + 1,
            offset_y + height + 1,
            radius * 2,
            radius * 2,
        )
    };
    if region.is_null() {
        return;
    }
    if unsafe { SetWindowRgn(hwnd, region, 1) } == 0 {
        unsafe { DeleteObject(region) };
    }
}

#[cfg(target_os = "linux")]
fn apply_linux_corner_radius(window: &tauri::WebviewWindow) {
    use gtk::prelude::*;
    const RADIUS: f64 = 6.0;
    let Ok(gtk_window) = window.gtk_window() else {
        return;
    };
    let Some(gdk_window) = gtk_window.window() else {
        return;
    };
    if gtk_window.is_maximized() {
        gdk_window.shape_combine_region(None, 0, 0);
        return;
    }
    let width = gtk_window.allocated_width();
    let height = gtk_window.allocated_height();
    if width <= 2 || height <= 2 {
        return;
    }
    let radius = RADIUS.min(width as f64 / 2.0).min(height as f64 / 2.0);
    let region = gtk::cairo::Region::create();
    let mut top_inset = Vec::new();
    for row in 0..radius.ceil() as i32 {
        let dy = radius - row as f64 - 0.5;
        let shift = (radius - (radius * radius - dy * dy).max(0.0).sqrt()).ceil() as i32;
        top_inset.push(shift.clamp(0, radius as i32));
    }
    let rows = top_inset.len() as i32;
    for row in 0..rows {
        let inset = top_inset[row as usize];
        let _ = region.union_rectangle(&gtk::cairo::RectangleInt::new(inset, row, width - inset * 2, 1));
        let bottom_inset = top_inset[rows as usize - 1 - row as usize];
        let _ = region.union_rectangle(&gtk::cairo::RectangleInt::new(bottom_inset, height - 1 - row, width - bottom_inset * 2, 1));
    }
    let _ = region.union_rectangle(&gtk::cairo::RectangleInt::new(0, rows, width, height - rows * 2));
    gdk_window.shape_combine_region(Some(&region), 0, 0);
}

fn resolve_data_root() -> String {
    #[cfg(target_os = "windows")]
    {
        static WINDOWS_ROOT: OnceLock<String> = OnceLock::new();
        return WINDOWS_ROOT.get_or_init(resolve_windows_sfx_data_root).clone();
    }
    #[cfg(not(target_os = "windows"))]
    {
        std::env::current_exe()
            .ok()
            .and_then(|path| path.parent().map(|parent| parent.to_path_buf()))
            .map(|path| path.to_string_lossy().into_owned())
            .unwrap_or_else(|| ".".to_string())
    }
}

#[cfg(target_os = "windows")]
fn acl_data_score(root: &std::path::Path) -> i32 {
    let acl = root.join("ACL");
    let mut score = 0;
    if acl.join("config.json").is_file() {
        score += 5;
    }
    if acl.join("accounts.json").is_file() {
        score += 5;
    }
    if acl.is_dir() {
        score += 1;
    }
    if acl.join("versions").is_dir() {
        score += 1;
    }
    if root.join(".minecraft-Java").is_dir() {
        score += 1;
    }
    score
}

#[cfg(target_os = "windows")]
fn acl_data_stamp(root: &std::path::Path) -> u64 {
    std::fs::metadata(root.join("ACL").join("config.json"))
        .and_then(|meta| meta.modified())
        .ok()
        .and_then(|time| time.duration_since(std::time::UNIX_EPOCH).ok())
        .map(|duration| duration.as_secs())
        .unwrap_or(0)
}

#[cfg(target_os = "windows")]
fn is_temp_update_root(path: &std::path::Path) -> bool {
    let lower = path.to_string_lossy().replace('/', "\\").to_lowercase();
    let temp = std::env::temp_dir().to_string_lossy().replace('/', "\\").to_lowercase();
    let temp = temp.trim_end_matches(['\\', '/']).to_string();
    (!temp.is_empty() && (lower == temp || lower.starts_with(&(temp + "\\"))))
        || lower.contains("\\temp\\acl-updates")
}

#[cfg(target_os = "windows")]
fn desktop_shortcut_target() -> Option<std::path::PathBuf> {
    use std::os::windows::process::CommandExt;
    const CREATE_NO_WINDOW: u32 = 0x08000000;
    let script = "$ws = New-Object -ComObject WScript.Shell; $p = Join-Path ([Environment]::GetFolderPath('Desktop')) 'All Craft Launcher.lnk'; if (Test-Path -LiteralPath $p) { $ws.CreateShortcut($p).TargetPath }";
    let output = std::process::Command::new("powershell")
        .args(["-NoProfile", "-NonInteractive", "-Command", script])
        .creation_flags(CREATE_NO_WINDOW)
        .output()
        .ok()?;
    if !output.status.success() {
        return None;
    }
    let text = String::from_utf8_lossy(&output.stdout).trim().to_string();
    if text.is_empty() {
        None
    } else {
        Some(std::path::PathBuf::from(text))
    }
}

#[cfg(target_os = "windows")]
fn scan_acl_data_roots(
    dir: &std::path::Path,
    depth: u32,
    deadline: std::time::Instant,
    visited: &mut u32,
    best: &mut Option<(i32, u64, std::path::PathBuf)>,
) {
    if depth == 0 || *visited > 24000 || std::time::Instant::now() >= deadline {
        return;
    }
    *visited += 1;
    let score = acl_data_score(dir);
    if score >= 5 {
        let stamp = acl_data_stamp(dir);
        let replace = match best {
            Some((best_score, best_stamp, _)) => score > *best_score || (score == *best_score && stamp > *best_stamp),
            None => true,
        };
        if replace {
            *best = Some((score, stamp, dir.to_path_buf()));
        }
        return;
    }
    let Ok(entries) = std::fs::read_dir(dir) else {
        return;
    };
    for entry in entries.flatten() {
        if *visited > 24000 || std::time::Instant::now() >= deadline {
            return;
        }
        let Ok(file_type) = entry.file_type() else {
            continue;
        };
        if !file_type.is_dir() || file_type.is_symlink() {
            continue;
        }
        let name = entry.file_name().to_string_lossy().to_lowercase();
        if name.starts_with('.')
            || matches!(
                name.as_str(),
                "appdata"
                    | "application data"
                    | "local settings"
                    | "node_modules"
                    | "windows"
                    | "program files"
                    | "program files (x86)"
                    | "programdata"
                    | "$recycle.bin"
                    | "system volume information"
                    | "windowsapps"
                    | "temp"
                    | "tmp"
                    | "target"
                    | "vendor"
                    | "dist"
                    | "microsoft"
                    | "packages"
                    | "onedrivetemp"
            )
        {
            continue;
        }
        scan_acl_data_roots(&entry.path(), depth - 1, deadline, visited, best);
    }
}

#[cfg(target_os = "windows")]
fn recover_legacy_data_root() -> Option<std::path::PathBuf> {
    if let Some(target) = desktop_shortcut_target() {
        if let Some(parent) = target.parent() {
            if acl_data_score(parent) >= 5 {
                return Some(parent.to_path_buf());
            }
        }
    }
    let mut best: Option<(i32, u64, std::path::PathBuf)> = None;
    let deadline = std::time::Instant::now() + std::time::Duration::from_millis(2600);
    let mut visited = 0u32;
    let profile = std::env::var("USERPROFILE").ok().map(std::path::PathBuf::from);
    if let Some(profile) = &profile {
        for name in ["Desktop", "Downloads", "Documents", "OneDrive", "OneDrive\\Desktop", "OneDrive\\Documents"] {
            let candidate = profile.join(name);
            if candidate.is_dir() {
                scan_acl_data_roots(&candidate, 2, deadline, &mut visited, &mut best);
            }
        }
        scan_acl_data_roots(profile, 2, deadline, &mut visited, &mut best);
    }
    if best.is_none() {
        for drive in ["D:\\", "E:\\", "F:\\", "G:\\"] {
            let root = std::path::Path::new(drive);
            if root.is_dir() {
                scan_acl_data_roots(root, 2, deadline, &mut visited, &mut best);
            }
        }
    }
    best.map(|(_, _, path)| path)
}

#[cfg(target_os = "windows")]
fn repair_legacy_update_entry(recovered_root: &std::path::Path, temp_root: &std::path::Path) {
    let Ok(sfx_raw) = std::env::var("ACL_SFX_PATH") else {
        return;
    };
    let sfx_src = std::path::PathBuf::from(sfx_raw.trim());
    let Ok(meta) = std::fs::metadata(&sfx_src) else {
        return;
    };
    if !meta.is_file() || meta.len() < 10_000_000 {
        return;
    }
    let sfx_norm = sfx_src.canonicalize().unwrap_or_else(|_| sfx_src.clone());
    let mut targets: Vec<std::path::PathBuf> = Vec::new();
    if let Some(shortcut_target) = desktop_shortcut_target() {
        if shortcut_target.parent().map(|parent| parent == recovered_root).unwrap_or(false) {
            targets.push(shortcut_target);
        }
    }
    if let Ok(entries) = std::fs::read_dir(recovered_root) {
        for entry in entries.flatten() {
            let path = entry.path();
            if path.extension().and_then(|ext| ext.to_str()).map(|ext| ext.eq_ignore_ascii_case("exe")) != Some(true) {
                continue;
            }
            let name = path.file_name().map(|name| name.to_string_lossy().to_lowercase()).unwrap_or_default();
            if !(name.contains("all-craft") || name.contains("allcraft") || name.contains("launcher")) {
                continue;
            }
            if let Ok(info) = std::fs::metadata(&path) {
                if info.is_file() && info.len() > 20_000_000 {
                    targets.push(path);
                }
            }
        }
    }
    for target in targets {
        let target_norm = target.canonicalize().unwrap_or_else(|_| target.clone());
        if target_norm == sfx_norm {
            continue;
        }
        let staged = target.with_file_name(format!(".acl-update-{}.exe", std::process::id()));
        if std::fs::copy(&sfx_src, &staged).is_ok() {
            let _ = std::fs::copy(&staged, &target);
            let _ = std::fs::remove_file(&staged);
        }
    }
    let _ = temp_root;
}

#[cfg(target_os = "windows")]
fn resolve_windows_sfx_data_root() -> String {
    if let Ok(sfx_root) = std::env::var("ACL_SFX_ROOT") {
        let trimmed = sfx_root.trim().to_string();
        if !trimmed.is_empty() {
            // The public SFX entry always owns its own folder. Never scan other
            // folders or inherit a root from a previous launcher/update.
            return trimmed;
        }
    }
    if let Some(root) = windows_sfx_parent_root() {
        return root.to_string_lossy().into_owned();
    }
    std::env::current_exe()
        .ok()
        .and_then(|path| path.parent().map(|parent| parent.to_path_buf()))
        .map(|path| path.to_string_lossy().into_owned())
        .unwrap_or_else(|| ".".to_string())
}

fn portable_data_root(_app: &tauri::App) -> String {
    resolve_data_root()
}

#[cfg(target_os = "windows")]
fn powershell_single_quote(value: &str) -> String {
    value.replace('\'', "''")
}

#[cfg(target_os = "windows")]
fn maybe_create_desktop_shortcut(root: &str) {
    use std::os::windows::process::CommandExt;
    use std::path::{Path, PathBuf};
    const CREATE_NO_WINDOW: u32 = 0x08000000;
    let acl_dir = Path::new(root).join("ACL");
    let _ = std::fs::create_dir_all(&acl_dir);
    let marker = acl_dir.join(".acl-desktop-shortcut-handled");
    let legacy_marker = Path::new(root).join(".acl-desktop-shortcut-handled");
    if legacy_marker.exists() {
        let _ = std::fs::remove_file(&legacy_marker);
    }
    if marker.exists() {
        return;
    }
    // Only the public SFX entry should manage the desktop shortcut. Running the
    // extracted inner executable directly (for diagnostics or development) must
    // never replace the user's shortcut with a cache folder that has no data.
    let source = std::env::var("ACL_SFX_PATH")
        .ok()
        .map(|value| value.trim().to_string())
        .filter(|value| !value.is_empty())
        .map(PathBuf::from);
    let Some(source) = source else {
        return;
    };
    let Some(source_dir) = source.parent().map(|path| path.to_path_buf()) else {
        return;
    };
    let desktop_output = match std::process::Command::new("powershell")
        .args(["-NoProfile", "-NonInteractive", "-Command", "[Environment]::GetFolderPath('Desktop')"])
        .creation_flags(CREATE_NO_WINDOW)
        .output()
    {
        Ok(output) if output.status.success() => output,
        _ => return,
    };
    let desktop_text = String::from_utf8_lossy(&desktop_output.stdout).trim().to_string();
    if desktop_text.is_empty() {
        return;
    }
    let desktop = PathBuf::from(&desktop_text);
    let normalize = |path: &Path| -> String {
        path.canonicalize()
            .unwrap_or_else(|_| path.to_path_buf())
            .to_string_lossy()
            .trim_end_matches(['\\', '/'])
            .to_lowercase()
    };
    let desktop_norm = normalize(&desktop);
    let source_norm = normalize(&source_dir);
    let starts_with_desktop = source_norm == desktop_norm
        || source_norm.starts_with(&(desktop_norm.clone() + "\\"));
    if starts_with_desktop {
        let _ = std::fs::write(&marker, b"skipped-desktop");
        return;
    }
    let shortcut = desktop.join("All Craft Launcher.lnk");
    if shortcut.exists() {
        // Keep another healthy launcher shortcut untouched; only repair a
        // shortcut whose target has been moved or deleted.
        let shortcut_escaped = powershell_single_quote(&shortcut.to_string_lossy());
        let target_output = std::process::Command::new("powershell")
            .args([
                "-NoProfile",
                "-NonInteractive",
                "-Command",
                &format!(
                    "$ws = New-Object -ComObject WScript.Shell; $s = $ws.CreateShortcut('{}'); if ($s.TargetPath) {{ $s.TargetPath }}",
                    shortcut_escaped
                ),
            ])
            .creation_flags(CREATE_NO_WINDOW)
            .output();
        let old_target = target_output
            .ok()
            .filter(|output| output.status.success())
            .map(|output| String::from_utf8_lossy(&output.stdout).trim().to_string())
            .unwrap_or_default();
        if old_target.is_empty() || Path::new(&old_target).is_file() {
            let _ = std::fs::write(&marker, b"existing-shortcut");
            return;
        }
    }
    let legacy_folder = desktop.join("All Craft Launcher");
    let legacy_shortcut = legacy_folder.join("All Craft Launcher.lnk");
    let source_text = source.to_string_lossy().to_string();
    let working_text = source_dir.to_string_lossy().to_string();
    let script = format!(
        "$ws = New-Object -ComObject WScript.Shell; $s = $ws.CreateShortcut('{}'); $s.TargetPath = '{}'; $s.WorkingDirectory = '{}'; $s.IconLocation = '{},0'; $s.Description = ''; $s.Save()",
        powershell_single_quote(&shortcut.to_string_lossy()),
        powershell_single_quote(&source_text),
        powershell_single_quote(&working_text),
        powershell_single_quote(&source_text),
    );
    // Mark the one-time attempt before spawning PowerShell so later launches never
    // create (or touch) the desktop shortcut again.
    let _ = std::fs::write(&marker, b"creating");
    let created = std::process::Command::new("powershell")
        .args(["-NoProfile", "-NonInteractive", "-Command", &script])
        .creation_flags(CREATE_NO_WINDOW)
        .status()
        .map(|status| status.success())
        .unwrap_or(false);
    if created && shortcut.exists() {
        if legacy_shortcut.exists() {
            let _ = std::fs::remove_file(&legacy_shortcut);
        }
        if legacy_folder.exists() && legacy_folder.read_dir().map(|mut entries| entries.next().is_none()).unwrap_or(false) {
            let _ = std::fs::remove_dir(&legacy_folder);
        }
        let _ = std::fs::write(&marker, b"created-direct");
    } else {
        let _ = std::fs::write(&marker, b"attempted");
    }
}

#[cfg(not(target_os = "windows"))]
fn maybe_create_desktop_shortcut(_root: &str) {}

#[cfg(target_os = "windows")]
fn windows_sfx_parent_root() -> Option<std::path::PathBuf> {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn GetCurrentProcessId() -> u32;
        fn CreateToolhelp32Snapshot(flags: u32, process_id: u32) -> *mut c_void;
        fn Process32FirstW(snapshot: *mut c_void, entry: *mut ProcessEntry32W) -> i32;
        fn Process32NextW(snapshot: *mut c_void, entry: *mut ProcessEntry32W) -> i32;
        fn OpenProcess(access: u32, inherit_handle: i32, process_id: u32) -> *mut c_void;
        fn QueryFullProcessImageNameW(process: *mut c_void, flags: u32, buffer: *mut u16, size: *mut u32) -> i32;
        fn CloseHandle(handle: *mut c_void) -> i32;
    }
    #[repr(C)]
    struct ProcessEntry32W {
        size: u32,
        usage: u32,
        process_id: u32,
        default_heap_id: usize,
        module_id: u32,
        threads: u32,
        parent_process_id: u32,
        priority_class: i32,
        flags: u32,
        exe_file: [u16; 260],
    }
    const SNAPSHOT_PROCESSES: u32 = 0x2;
    const QUERY_LIMITED: u32 = 0x1000;
    const INVALID_HANDLE: *mut c_void = -1isize as *mut c_void;
    let exe_path = std::env::current_exe().ok()?;
    let exe_text = exe_path.to_string_lossy().to_lowercase();
    if !exe_text.contains("\\acl\\portable\\") {
        return None;
    }
    let current_pid = unsafe { GetCurrentProcessId() };
    let snapshot = unsafe { CreateToolhelp32Snapshot(SNAPSHOT_PROCESSES, 0) };
    if snapshot.is_null() || snapshot == INVALID_HANDLE {
        return None;
    }
    let mut entry = ProcessEntry32W {
        size: std::mem::size_of::<ProcessEntry32W>() as u32,
        usage: 0,
        process_id: 0,
        default_heap_id: 0,
        module_id: 0,
        threads: 0,
        parent_process_id: 0,
        priority_class: 0,
        flags: 0,
        exe_file: [0; 260],
    };
    let mut parent_pid = 0u32;
    let mut ok = unsafe { Process32FirstW(snapshot, &mut entry) };
    while ok != 0 {
        if entry.process_id == current_pid {
            parent_pid = entry.parent_process_id;
            break;
        }
        entry.size = std::mem::size_of::<ProcessEntry32W>() as u32;
        ok = unsafe { Process32NextW(snapshot, &mut entry) };
    }
    unsafe { CloseHandle(snapshot) };
    if parent_pid == 0 || parent_pid == current_pid {
        return None;
    }
    let parent = unsafe { OpenProcess(QUERY_LIMITED, 0, parent_pid) };
    if parent.is_null() {
        return None;
    }
    let mut buffer = [0u16; 1024];
    let mut size = buffer.len() as u32;
    let read = unsafe { QueryFullProcessImageNameW(parent, 0, buffer.as_mut_ptr(), &mut size) };
    unsafe { CloseHandle(parent) };
    if read == 0 || size == 0 {
        return None;
    }
    let parent_path = std::path::PathBuf::from(String::from_utf16_lossy(&buffer[..size as usize]));
    let parent_text = parent_path.to_string_lossy().to_lowercase();
    if parent_text == exe_text || !parent_text.ends_with(".exe") {
        return None;
    }
    let name = parent_path.file_name()?.to_string_lossy().to_lowercase();
    if !name.contains("all-craft-launcher") {
        return None;
    }
    parent_path.parent().map(|value| value.to_path_buf())
}

#[cfg(target_os = "windows")]
static INSTANCE_MUTEX: OnceLock<isize> = OnceLock::new();

#[cfg(target_os = "windows")]
fn instance_key(root: &str) -> u64 {
    let normalized = root.trim_end_matches(['\\', '/']).replace('/', "\\").to_lowercase();
    let mut hash: u64 = 0xcbf29ce484222325;
    for byte in normalized.as_bytes() {
        hash ^= u64::from(*byte);
        hash = hash.wrapping_mul(0x100000001b3);
    }
    hash
}

#[cfg(target_os = "windows")]
fn instance_root() -> String {
    if let Ok(sfx_root) = std::env::var("ACL_SFX_ROOT") {
        let trimmed = sfx_root.trim();
        if !trimmed.is_empty() {
            return trimmed.to_string();
        }
    }
    if let Some(root) = windows_sfx_parent_root() {
        return root.to_string_lossy().into_owned();
    }
    std::env::current_exe()
        .ok()
        .and_then(|path| path.parent().map(|parent| parent.to_path_buf()))
        .map(|path| path.to_string_lossy().into_owned())
        .unwrap_or_else(|| ".".to_string())
}

#[cfg(target_os = "windows")]
fn instance_window_file(root: &str) -> std::path::PathBuf {
    std::path::Path::new(root).join("ACL").join(".instance.window")
}

#[cfg(target_os = "windows")]
fn read_instance_pid(root: &str) -> Option<u32> {
    std::fs::read_to_string(instance_window_file(root))
        .ok()
        .and_then(|text| text.trim().parse::<u32>().ok())
        .filter(|pid| *pid > 0)
}

#[cfg(target_os = "windows")]
fn record_instance_pid(root: &str) {
    let path = instance_window_file(root);
    if let Some(parent) = path.parent() {
        let _ = std::fs::create_dir_all(parent);
    }
    let _ = std::fs::write(path, std::process::id().to_string());
}

#[cfg(target_os = "windows")]
fn instance_pipe_name(root: &str) -> Vec<u16> {
    use std::os::windows::ffi::OsStrExt;
    let name = format!("\\\\.\\pipe\\AllCraftLauncher.Instance.{:016x}", instance_key(root));
    std::ffi::OsStr::new(&name).encode_wide().chain(std::iter::once(0)).collect()
}

#[cfg(target_os = "windows")]
fn wake_existing_instance(root: &str) -> bool {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn WaitNamedPipeW(name: *const u16, timeout: u32) -> i32;
        fn CreateFileW(
            name: *const u16,
            access: u32,
            share: u32,
            security: *mut c_void,
            disposition: u32,
            flags: u32,
            template: *mut c_void,
        ) -> *mut c_void;
        fn WriteFile(handle: *mut c_void, buffer: *const u8, len: u32, written: *mut u32, overlapped: *mut c_void) -> i32;
        fn ReadFile(handle: *mut c_void, buffer: *mut u8, len: u32, read: *mut u32, overlapped: *mut c_void) -> i32;
        fn CloseHandle(handle: *mut c_void) -> i32;
    }
    const GENERIC_READ_WRITE: u32 = 0xC0000000;
    const OPEN_EXISTING: u32 = 3;
    let wide_name = instance_pipe_name(root);
    for _ in 0..80 {
        unsafe { WaitNamedPipeW(wide_name.as_ptr(), 120) };
        let handle = unsafe {
            CreateFileW(wide_name.as_ptr(), GENERIC_READ_WRITE, 0, ptr::null_mut(), OPEN_EXISTING, 0, ptr::null_mut())
        };
        if !handle.is_null() && handle as isize != -1 {
            let message = b"show\n";
            let mut written = 0u32;
            let wrote = unsafe { WriteFile(handle, message.as_ptr(), message.len() as u32, &mut written, ptr::null_mut()) };
            if wrote != 0 && written > 0 {
                let mut buffer = [0u8; 16];
                let mut read = 0u32;
                unsafe { ReadFile(handle, buffer.as_mut_ptr(), buffer.len() as u32, &mut read, ptr::null_mut()) };
                unsafe { CloseHandle(handle) };
                return true;
            }
            unsafe { CloseHandle(handle) };
        }
        std::thread::sleep(std::time::Duration::from_millis(80));
    }
    false
}

#[cfg(target_os = "windows")]
fn start_instance_pipe_server(root: String) {
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn CreateNamedPipeW(
            name: *const u16,
            open_mode: u32,
            pipe_mode: u32,
            max_instances: u32,
            out_buffer_size: u32,
            in_buffer_size: u32,
            default_timeout: u32,
            security: *mut c_void,
        ) -> *mut c_void;
        fn ConnectNamedPipe(handle: *mut c_void, overlapped: *mut c_void) -> i32;
        fn ReadFile(handle: *mut c_void, buffer: *mut u8, len: u32, read: *mut u32, overlapped: *mut c_void) -> i32;
        fn WriteFile(handle: *mut c_void, buffer: *const u8, len: u32, written: *mut u32, overlapped: *mut c_void) -> i32;
        fn DisconnectNamedPipe(handle: *mut c_void) -> i32;
        fn CloseHandle(handle: *mut c_void) -> i32;
        fn GetLastError() -> u32;
    }
    const PIPE_ACCESS_DUPLEX: u32 = 0x00000003;
    const PIPE_REJECT_REMOTE_CLIENTS: u32 = 0x00000008;
    const ERROR_PIPE_CONNECTED: u32 = 535;
    let wide_name = instance_pipe_name(&root);
    std::thread::spawn(move || loop {
        let handle = unsafe {
            CreateNamedPipeW(wide_name.as_ptr(), PIPE_ACCESS_DUPLEX, PIPE_REJECT_REMOTE_CLIENTS, 255, 64, 64, 0, ptr::null_mut())
        };
        if handle.is_null() || handle as isize == -1 {
            std::thread::sleep(Duration::from_millis(120));
            continue;
        }
        let connected = unsafe { ConnectNamedPipe(handle, ptr::null_mut()) };
        let ready = connected != 0 || unsafe { GetLastError() } == ERROR_PIPE_CONNECTED;
        if ready {
            let mut buffer = [0u8; 32];
            let mut read = 0u32;
            let received = unsafe { ReadFile(handle, buffer.as_mut_ptr(), buffer.len() as u32, &mut read, ptr::null_mut()) };
            if received != 0 && read >= 4 && &buffer[..4] == b"show" {
                if let Some(app) = APP_HANDLE.get() {
                    let shown = app.clone();
                    let runner = app.clone();
                    let _ = runner.run_on_main_thread(move || show_main_window(&shown));
                    let reply = b"ok\n";
                    let mut written = 0u32;
                    let _ = unsafe { WriteFile(handle, reply.as_ptr(), reply.len() as u32, &mut written, ptr::null_mut()) };
                }
            }
        }
        unsafe {
            DisconnectNamedPipe(handle);
            CloseHandle(handle);
        }
    });
}

#[cfg(target_os = "windows")]
fn activate_existing_instance(root: &str) -> bool {
    use std::os::windows::ffi::OsStrExt;
    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn CreateMutexW(attributes: *mut c_void, initial_owner: i32, name: *const u16) -> *mut c_void;
        fn GetLastError() -> u32;
        fn SetLastError(code: u32);
        fn CloseHandle(handle: *mut c_void) -> i32;
    }
    const ERROR_ALREADY_EXISTS: u32 = 183;
    let mutex_name = format!("Local\\AllCraftLauncher.SingleInstance.{:016x}", instance_key(root));
    let mut wide_name: Vec<u16> = std::ffi::OsStr::new(&mutex_name).encode_wide().chain(std::iter::once(0)).collect();
    unsafe { SetLastError(0) };
    let handle = unsafe { CreateMutexW(ptr::null_mut(), 0, wide_name.as_mut_ptr()) };
    if handle.is_null() {
        return false;
    }
    if unsafe { GetLastError() } != ERROR_ALREADY_EXISTS {
        let _ = INSTANCE_MUTEX.set(handle as isize);
        return false;
    }
    unsafe { CloseHandle(handle) };
    let _ = wake_existing_instance(root);
    true
}

fn setup_tray(app: &tauri::App) -> tauri::Result<()> {
    if app.tray_by_id("acl-tray").is_some() {
        return Ok(());
    }
    let menu = build_tray_menu(app, "zh_cn")?;
    let mut builder = TrayIconBuilder::with_id("acl-tray")
        .menu(&menu)
        .show_menu_on_left_click(false)
        .tooltip("ACL");
    if let Some(icon) = app.default_window_icon() {
        builder = builder.icon(icon.clone());
    }
    builder
        .on_menu_event(|app, event| match event.id().as_ref() {
            "acl-open" => show_main_window(app),
            "acl-quit" => {
                let _ = app.emit("acl://tray-quit", ());
            }
            _ => {}
        })
        .on_tray_icon_event(|tray, event| match event {
            TrayIconEvent::Click {
                button: MouseButton::Left,
                ..
            }
            | TrayIconEvent::DoubleClick {
                button: MouseButton::Left,
                ..
            } => show_main_window(tray.app_handle()),
            _ => {}
        })
        .build(app)?;
    Ok(())
}

#[cfg(target_os = "windows")]
fn deploy_bundled_helpers(root: &str) {
    const HELPER: &[u8] = include_bytes!("../resources/msixvc-native.exe");
    let path = std::path::Path::new(root)
        .join("ACL")
        .join("bin")
        .join("msixvc-native.exe");
    if let Some(parent) = path.parent() {
        let _ = std::fs::create_dir_all(parent);
    }
    let needs_write = std::fs::metadata(&path)
        .map(|meta| meta.len() as usize != HELPER.len())
        .unwrap_or(true);
    if needs_write {
        let _ = std::fs::write(&path, HELPER);
    }
}

fn deploy_auto_lan_helper(root: &str) {
    let bin_dir = std::path::Path::new(root).join("ACL").join("bin");
    let _ = std::fs::create_dir_all(&bin_dir);
    let helpers: [(&str, &[u8]); 5] = [
        ("auto-lan-26.4.1.jar", include_bytes!("../resources/auto-lan-26.4.1.jar")),
        ("auto-lan-26.3.0.jar", include_bytes!("../resources/auto-lan-26.3.0.jar")),
        ("auto-lan-26.2.0.jar", include_bytes!("../resources/auto-lan-26.2.0.jar")),
        ("auto-lan-26.1.jar", include_bytes!("../resources/auto-lan-26.1.jar")),
        ("auto-lan-1.21.10.jar", include_bytes!("../resources/auto-lan-1.21.10.jar")),
    ];
    for (name, data) in helpers {
        let path = bin_dir.join(name);
        let needs_write = std::fs::metadata(&path)
            .map(|meta| meta.len() as usize != data.len())
            .unwrap_or(true);
        if needs_write {
            let _ = std::fs::write(&path, data);
        }
    }
}

fn deploy_bedrock_tunnel_helper(root: &str) {
    let bin_dir = std::path::Path::new(root).join("ACL").join("bin");
    let _ = std::fs::create_dir_all(&bin_dir);
    #[cfg(target_os = "windows")]
    {
        const CORE: &[u8] = include_bytes!("../resources/easytier/windows-x86_64/easytier-core.exe");
        const PACKET: &[u8] = include_bytes!("../resources/easytier/windows-x86_64/Packet.dll");
        for (name, data) in [("easytier-core.exe", CORE), ("Packet.dll", PACKET)] {
            let path = bin_dir.join(name);
            let needs_write = std::fs::metadata(&path)
                .map(|meta| meta.len() as usize != data.len())
                .unwrap_or(true);
            if needs_write {
                let _ = std::fs::write(&path, data);
            }
        }
    }
    #[cfg(target_os = "macos")]
    {
        use std::os::unix::fs::PermissionsExt;
        const CORE: &[u8] = include_bytes!("../resources/easytier/macos-aarch64/easytier-core");
        let path = bin_dir.join("easytier-core");
        let needs_write = std::fs::metadata(&path)
            .map(|meta| meta.len() as usize != CORE.len())
            .unwrap_or(true);
        if needs_write {
            let _ = std::fs::write(&path, CORE);
        }
        let _ = std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o755));
    }
    #[cfg(all(unix, not(target_os = "macos")))]
    {
        use std::os::unix::fs::PermissionsExt;
        const CORE: &[u8] = include_bytes!("../resources/easytier/linux-x86_64/easytier-core");
        let path = bin_dir.join("easytier-core");
        let needs_write = std::fs::metadata(&path)
            .map(|meta| meta.len() as usize != CORE.len())
            .unwrap_or(true);
        if needs_write {
            let _ = std::fs::write(&path, CORE);
        }
        let _ = std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o755));
    }
}

fn deploy_loader_metadata_snapshots(root: &str) {
    let bin_dir = std::path::Path::new(root).join("ACL").join("bin");
    let _ = std::fs::create_dir_all(&bin_dir);
    let snapshots: [(&str, &[u8]); 2] = [
        ("neoforge-metadata.xml", include_bytes!("../resources/neoforge-metadata.xml")),
        ("forge-metadata.xml", include_bytes!("../resources/forge-metadata.xml")),
    ];
    for (name, data) in snapshots {
        let path = bin_dir.join(name);
        let needs_write = std::fs::metadata(&path)
            .map(|meta| meta.len() as usize != data.len())
            .unwrap_or(true);
        if needs_write {
            let _ = std::fs::write(&path, data);
        }
    }
}

pub fn run() {
    #[cfg(target_os = "windows")]
    let launch_root = instance_root();
    #[cfg(target_os = "windows")]
    if activate_existing_instance(&launch_root) {
        return;
    }
    tauri::Builder::default()
        .setup(|app| {
            let _ = SPLASH_STARTED.set(Instant::now());
            if let Some(splash) = app.get_webview_window("splash") {
                let _ = splash.show();
                let _ = splash.set_focus();
            }
            #[cfg(target_os = "windows")]
            for (label, window) in app.webview_windows() {
                if label == "main" || label == "splash" {
                    apply_windows_corner_radius(&window);
                }
            }
            #[cfg(target_os = "linux")]
            for (label, window) in app.webview_windows() {
                if label == "main" || label == "splash" {
                    apply_linux_corner_radius(&window);
                }
            }
            let root = portable_data_root(app);
            #[cfg(target_os = "windows")]
            deploy_bundled_helpers(&root);
            deploy_loader_metadata_snapshots(&root);
            deploy_auto_lan_helper(&root);
            deploy_bedrock_tunnel_helper(&root);
            let shortcut_root = root.clone();
            std::thread::spawn(move || {
                maybe_create_desktop_shortcut(&shortcut_root);
            });
            let options = json!({ "root": root }).to_string();
            let c_options = CString::new(options).map_err(|_| "options contain NUL byte")?;
            let core = unsafe { acl_core_create(c_options.as_ptr()) };
            if core.is_null() {
                return Err("failed to create acl_core".into());
            }
            let ensure_payload = CString::new("{}").map_err(|_| "invalid payload")?;
            let ensured = unsafe { acl_dirs_ensure(core, ensure_payload.as_ptr()) };
            if !ensured.json.is_null() {
                unsafe { acl_free_string(ensured.json) };
            }
            #[cfg(target_os = "windows")]
            record_instance_pid(&root);
            let _ = APP_HANDLE.set(app.handle().clone());
            #[cfg(target_os = "windows")]
            start_instance_pipe_server(root.clone());
            unsafe { acl_core_set_event_sink(core, Some(core_event_sink), ptr::null_mut()) };
            app.manage(CoreState { ptr: core, lock: Mutex::new(()) });
            if let Err(error) = setup_tray(app) {
                eprintln!("tray setup failed: {error}");
            }
            let fallback_handle = app.handle().clone();
            std::thread::spawn(move || {
                std::thread::sleep(Duration::from_millis(6000));
                let handle = fallback_handle.clone();
                let _ = fallback_handle.run_on_main_thread(move || {
                    show_main_window(&handle);
                });
            });
            Ok(())
        })
        .on_window_event(|window, event| {
            #[cfg(target_os = "linux")]
            if let WindowEvent::Resized(_) = event {
                if window.label() == "main" {
                    if let Some(main_window) = window.app_handle().get_webview_window("main") {
                        apply_linux_corner_radius(&main_window);
                    }
                }
            }
            #[cfg(target_os = "windows")]
            if let WindowEvent::Resized(_) = event {
                if window.label() == "main" {
                    if let Some(main_window) = window.app_handle().get_webview_window("main") {
                        apply_windows_corner_radius(&main_window);
                    }
                }
            }
            if let WindowEvent::CloseRequested { api, .. } = event {
                if window.label() == "main" && !FORCE_QUITTING.load(Ordering::SeqCst) {
                    if MINIMIZE_ON_CLOSE.load(Ordering::SeqCst) {
                        api.prevent_close();
                        let _ = window.hide();
                    } else if FRONTEND_READY.load(Ordering::SeqCst) {
                        api.prevent_close();
                        let _ = window.app_handle().emit("acl://close-requested", ());
                    }
                }
            }
        })
        .invoke_handler(tauri::generate_handler![
            system_ping,
            system_info,
            app_bootstrap,
            dirs_ensure,
            config_get,
            config_update,
            skins_list,
            skin_select,
            java_skin_pack_save,
            microsoft_skin_lookup,
            skin_import,
            skin_update,
            skin_remove,
            capes_list,
            cape_select,
            cape_import,
            cape_remove,
            versions_list,
            version_select,
            catalog_java,
            download_source_probe,
            catalog_bedrock,
            java_loader_versions,
            accounts_status,
            microsoft_profile,
            microsoft_skin_apply,
            microsoft_cape_apply,
            account_begin_microsoft,
            account_begin_authorization,
            account_poll_authorization,
            account_cancel_authorization,
            launch_prepare,
            java_prepare,
            java_launch,
            java_install,
            java_install_cancel,
            version_remove,
            version_meta_update,
            version_export_script,
            version_export_modpack,
            version_hash,
            java_detect,
            java_ensure,
            java_diagnose,
            java_repair,
            account_poll_microsoft,
            account_signout,
            account_switch,
            account_remove,
            bedrock_compatibility,
            bedrock_runtime_install,
            bedrock_runtime_uninstall,
            bedrock_runtime_open,
            bedrock_runtime_auto_update,
            bedrock_game_install,
            bedrock_install_cancel,
            bedrock_launch,
            network_local_address,
            bedrock_addon_list,
            bedrock_addon_import,
            bedrock_cape_select,
            bedrock_skin_save,
            bedrock_addon_remove,
            bedrock_resource_search,
            bedrock_resource_install,
            bedrock_resource_detail,
            launch_window_status,
            launch_cancel,
            multiplayer_overview,
            multiplayer_room_save,
            multiplayer_room_remove,
            multiplayer_friend_save,
            multiplayer_friend_remove,
            multiplayer_lan_alive,
            multiplayer_scan_lan,
            multiplayer_probe_stun,
            lobby_overview,
            lobby_refresh,
            lobby_room_publish,
            lobby_room_remove,
            lobby_room_policy_set,
            lobby_room_policy_get,
            lobby_server_publish,
            lobby_server_remove,
            terracotta_status,
            terracotta_install,
            terracotta_cancel,
            terracotta_start,
            terracotta_join,
            terracotta_reset,
            terracotta_stop,
            bedrock_tunnel_start,
            bedrock_tunnel_stop,
            bedrock_tunnel_status,
            friend_account_send_code,
            friend_account_register,
            friend_account_verify_email,
            friend_account_login,
            friend_account_refresh_session,
            friend_account_login_2fa,
            friend_account_login_2fa_resend,
            friend_account_logout,
            friend_account_rename,
            friend_account_set_avatar,
            friend_account_link_microsoft,
            friend_account_unlink_microsoft,
            friend_account_2fa_code,
            friend_account_2fa_enable,
            friend_account_2fa_disable,
            friend_account_delete_code,
            friend_account_delete,
            friend_account_sessions,
            friend_account_session_revoke,
            friend_account_password_change,
            friend_account_password_reset,
            resource_search,
            resource_versions,
            resource_import_files,
            resource_install,
            resource_install_cancel,
            resource_library,
            resource_remove,
            web_fetch,
            network_status,
            skin_library_search,
            skin_library_texture,
            friend_overview,
            friend_add,
            friend_request_respond,
            friend_request_cancel,
            friend_remove,
            friend_update,
            friend_invite_create,
            friend_invite_respond,
            friend_invite_cancel,
            friend_join_request_create,
            friend_join_request_respond,
            friend_join_request_cancel,
            server_cores,
            server_versions,
            server_inspect,
            server_install,
            server_list,
            server_prepare,
            server_configure,
            server_status,
            server_start,
            server_stop,
            server_backup,
            java_verify,
            version_repair,
            version_import_game,
            mods_scan,
            world_backups,
            world_backup,
            world_restore,
            open_external_url,
            http_get_text,
            download_app_update,
            install_app_update,
            wallpaper_load,
            wallpaper_save,
            wallpaper_clear,
            open_directory,
            pick_files,
            pick_directory,
            set_minimize_on_close,
            set_tray_language,
            force_quit,
            present_main_window,
            window_minimize,
            window_close,
            window_toggle_maximize,
            app_ready,
            abi_version
        ])
        .run(tauri::generate_context!())
        .expect("failed to run All craft launcher");
}
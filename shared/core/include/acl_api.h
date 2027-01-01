#ifndef ACL_API_H
#define ACL_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AclCore AclCore;

typedef struct AclResult {
  int32_t code;
  char* json;
} AclResult;

typedef void (*AclEventSink)(void* user_data, const char* event_json);

uint32_t acl_abi_version(void);

AclCore* acl_core_create(const char* options_json);

void acl_core_destroy(AclCore* core);

void acl_core_set_event_sink(AclCore* core, AclEventSink sink, void* user_data);

AclResult acl_system_ping(AclCore* core, const char* request_json);

AclResult acl_system_info(AclCore* core, const char* request_json);

AclResult acl_bootstrap(AclCore* core, const char* request_json);

AclResult acl_dirs_ensure(AclCore* core, const char* request_json);

AclResult acl_config_get(AclCore* core, const char* request_json);

AclResult acl_config_update(AclCore* core, const char* request_json);

AclResult acl_skins_list(AclCore* core, const char* request_json);

AclResult acl_skin_select(AclCore* core, const char* request_json);

AclResult acl_java_skin_pack_save(AclCore* core, const char* request_json);
AclResult acl_microsoft_skin_lookup(AclCore* core, const char* request_json);
AclResult acl_skin_import(AclCore* core, const char* request_json);
AclResult acl_skin_update(AclCore* core, const char* request_json);
AclResult acl_skin_remove(AclCore* core, const char* request_json);
AclResult acl_capes_list(AclCore* core, const char* request_json);
AclResult acl_cape_select(AclCore* core, const char* request_json);
AclResult acl_cape_import(AclCore* core, const char* request_json);
AclResult acl_cape_remove(AclCore* core, const char* request_json);

AclResult acl_versions_list(AclCore* core, const char* request_json);

AclResult acl_version_select(AclCore* core, const char* request_json);

AclResult acl_catalog_java(AclCore* core, const char* request_json);

AclResult acl_download_source_probe(AclCore* core, const char* request_json);

AclResult acl_catalog_bedrock(AclCore* core, const char* request_json);

AclResult acl_java_loader_versions(AclCore* core, const char* request_json);

AclResult acl_accounts_status(AclCore* core, const char* request_json);

AclResult acl_account_begin_microsoft(AclCore* core, const char* request_json);

AclResult acl_account_begin_authorization(AclCore* core, const char* request_json);

AclResult acl_account_complete_authorization(AclCore* core, const char* request_json);

AclResult acl_launch_prepare(AclCore* core, const char* request_json);

AclResult acl_java_prepare(AclCore* core, const char* request_json);

AclResult acl_java_launch(AclCore* core, const char* request_json);

AclResult acl_java_install(AclCore* core, const char* request_json);
AclResult acl_java_install_cancel(AclCore* core, const char* request_json);

AclResult acl_version_remove(AclCore* core, const char* request_json);
AclResult acl_version_meta_update(AclCore* core, const char* request_json);
AclResult acl_version_export_script(AclCore* core, const char* request_json);
AclResult acl_version_export_modpack(AclCore* core, const char* request_json);
AclResult acl_version_import_game(AclCore* core, const char* request_json);

AclResult acl_version_hash(AclCore* core, const char* request_json);

AclResult acl_java_detect(AclCore* core, const char* request_json);
AclResult acl_java_ensure(AclCore* core, const char* request_json);

AclResult acl_account_poll_microsoft(AclCore* core, const char* request_json);

AclResult acl_account_signout(AclCore* core, const char* request_json);
AclResult acl_account_switch(AclCore* core, const char* request_json);
AclResult acl_account_remove(AclCore* core, const char* request_json);
AclResult acl_microsoft_profile(AclCore* core, const char* request_json);
AclResult acl_microsoft_skin_apply(AclCore* core, const char* request_json);
AclResult acl_microsoft_cape_apply(AclCore* core, const char* request_json);

AclResult acl_bedrock_compatibility(AclCore* core, const char* request_json);

AclResult acl_bedrock_runtime_install(AclCore* core, const char* request_json);
AclResult acl_bedrock_runtime_uninstall(AclCore* core, const char* request_json);
AclResult acl_bedrock_runtime_open(AclCore* core, const char* request_json);

AclResult acl_bedrock_runtime_auto_update(AclCore* core, const char* request_json);
AclResult acl_bedrock_game_install(AclCore* core, const char* request_json);
AclResult acl_bedrock_install_cancel(AclCore* core, const char* request_json);

AclResult acl_bedrock_launch(AclCore* core, const char* request_json);
AclResult acl_bedrock_addon_list(AclCore* core, const char* request_json);
AclResult acl_bedrock_addon_import(AclCore* core, const char* request_json);
AclResult acl_bedrock_cape_select(AclCore* core, const char* request_json);
AclResult acl_bedrock_skin_save(AclCore* core, const char* request_json);
AclResult acl_bedrock_addon_remove(AclCore* core, const char* request_json);
AclResult acl_bedrock_resource_search(AclCore* core, const char* request_json);
AclResult acl_bedrock_resource_install(AclCore* core, const char* request_json);
AclResult acl_bedrock_resource_detail(AclCore* core, const char* request_json);

AclResult acl_launch_window_status(AclCore* core, const char* request_json);
AclResult acl_network_local_address(AclCore* core, const char* request_json);
AclResult acl_launch_cancel(AclCore* core, const char* request_json);

AclResult acl_multiplayer_overview(AclCore* core, const char* request_json);

AclResult acl_multiplayer_room_save(AclCore* core, const char* request_json);

AclResult acl_multiplayer_room_remove(AclCore* core, const char* request_json);

AclResult acl_multiplayer_friend_save(AclCore* core, const char* request_json);

AclResult acl_multiplayer_friend_remove(AclCore* core, const char* request_json);

AclResult acl_multiplayer_lan_alive(AclCore* core, const char* request_json);
AclResult acl_multiplayer_scan_lan(AclCore* core, const char* request_json);

AclResult acl_multiplayer_probe_stun(AclCore* core, const char* request_json);

AclResult acl_lobby_overview(AclCore* core, const char* request_json);
AclResult acl_lobby_refresh(AclCore* core, const char* request_json);

AclResult acl_lobby_room_publish(AclCore* core, const char* request_json);

AclResult acl_lobby_room_remove(AclCore* core, const char* request_json);

AclResult acl_lobby_room_policy_set(AclCore* core, const char* request_json);

AclResult acl_lobby_room_policy_get(AclCore* core, const char* request_json);

AclResult acl_lobby_server_publish(AclCore* core, const char* request_json);

AclResult acl_lobby_server_remove(AclCore* core, const char* request_json);

AclResult acl_terracotta_status(AclCore* core, const char* request_json);

AclResult acl_terracotta_install(AclCore* core, const char* request_json);

AclResult acl_terracotta_start(AclCore* core, const char* request_json);

AclResult acl_terracotta_join(AclCore* core, const char* request_json);

AclResult acl_terracotta_reset(AclCore* core, const char* request_json);

AclResult acl_terracotta_stop(AclCore* core, const char* request_json);

AclResult acl_terracotta_cancel(AclCore* core, const char* request_json);
AclResult acl_bedrock_tunnel_start(AclCore* core, const char* request_json);
AclResult acl_bedrock_tunnel_stop(AclCore* core, const char* request_json);
AclResult acl_bedrock_tunnel_status(AclCore* core, const char* request_json);

AclResult acl_friend_account_send_code(AclCore* core, const char* request_json);
AclResult acl_friend_account_register(AclCore* core, const char* request_json);
AclResult acl_friend_account_verify_email(AclCore* core, const char* request_json);
AclResult acl_friend_account_login(AclCore* core, const char* request_json);
AclResult acl_friend_account_refresh_session(AclCore* core, const char* request_json);
AclResult acl_friend_account_login_2fa(AclCore* core, const char* request_json);
AclResult acl_friend_account_login_2fa_resend(AclCore* core, const char* request_json);
AclResult acl_friend_account_logout(AclCore* core, const char* request_json);
AclResult acl_friend_account_rename(AclCore* core, const char* request_json);
AclResult acl_friend_account_set_avatar(AclCore* core, const char* request_json);
AclResult acl_friend_account_link_microsoft(AclCore* core, const char* request_json);
AclResult acl_friend_account_unlink_microsoft(AclCore* core, const char* request_json);
AclResult acl_friend_account_2fa_code(AclCore* core, const char* request_json);
AclResult acl_friend_account_2fa_enable(AclCore* core, const char* request_json);
AclResult acl_friend_account_2fa_disable(AclCore* core, const char* request_json);
AclResult acl_friend_account_delete_code(AclCore* core, const char* request_json);
AclResult acl_friend_account_delete(AclCore* core, const char* request_json);
AclResult acl_friend_account_sessions(AclCore* core, const char* request_json);
AclResult acl_friend_account_session_revoke(AclCore* core, const char* request_json);
AclResult acl_friend_account_password_change(AclCore* core, const char* request_json);
AclResult acl_friend_account_password_reset(AclCore* core, const char* request_json);
AclResult acl_resource_search(AclCore* core, const char* request_json);
AclResult acl_resource_versions(AclCore* core, const char* request_json);
AclResult acl_resource_import_files(AclCore* core, const char* request_json);
AclResult acl_resource_install(AclCore* core, const char* request_json);
AclResult acl_resource_install_cancel(AclCore* core, const char* request_json);
AclResult acl_resource_library(AclCore* core, const char* request_json);
AclResult acl_resource_remove(AclCore* core, const char* request_json);
AclResult acl_network_status(AclCore* core, const char* request_json);
AclResult acl_network_probe(const char* request_json);
AclResult acl_skin_library_search(AclCore* core, const char* request_json);
AclResult acl_skin_library_texture(AclCore* core, const char* request_json);
AclResult acl_skin_library_texture_direct(const char* request_json);
AclResult acl_friend_overview(AclCore* core, const char* request_json);
AclResult acl_friend_add(AclCore* core, const char* request_json);
AclResult acl_friend_request_respond(AclCore* core, const char* request_json);
AclResult acl_friend_request_cancel(AclCore* core, const char* request_json);
AclResult acl_friend_remove(AclCore* core, const char* request_json);
AclResult acl_friend_update(AclCore* core, const char* request_json);
AclResult acl_friend_invite_create(AclCore* core, const char* request_json);
AclResult acl_friend_invite_respond(AclCore* core, const char* request_json);
AclResult acl_friend_invite_cancel(AclCore* core, const char* request_json);
AclResult acl_friend_join_request_create(AclCore* core, const char* request_json);
AclResult acl_friend_join_request_respond(AclCore* core, const char* request_json);
AclResult acl_friend_join_request_cancel(AclCore* core, const char* request_json);

AclResult acl_server_cores(AclCore* core, const char* request_json);
AclResult acl_server_versions(AclCore* core, const char* request_json);
AclResult acl_server_inspect(AclCore* core, const char* request_json);
AclResult acl_server_install(AclCore* core, const char* request_json);
AclResult acl_server_list(AclCore* core, const char* request_json);
AclResult acl_server_prepare(AclCore* core, const char* request_json);

AclResult acl_server_configure(AclCore* core, const char* request_json);

AclResult acl_server_status(AclCore* core, const char* request_json);

AclResult acl_server_start(AclCore* core, const char* request_json);

AclResult acl_server_stop(AclCore* core, const char* request_json);

AclResult acl_server_backup(AclCore* core, const char* request_json);
AclResult acl_java_verify(AclCore* core, const char* request_json);
AclResult acl_java_diagnose(AclCore* core, const char* request_json);
AclResult acl_java_repair(AclCore* core, const char* request_json);
AclResult acl_version_repair(AclCore* core, const char* request_json);
AclResult acl_mods_scan(AclCore* core, const char* request_json);
AclResult acl_world_backups(AclCore* core, const char* request_json);
AclResult acl_world_backup(AclCore* core, const char* request_json);
AclResult acl_world_restore(AclCore* core, const char* request_json);
AclResult acl_web_fetch(AclCore* core, const char* request_json);

void acl_free_string(char* value);

#ifdef __cplusplus
}
#endif

#endif
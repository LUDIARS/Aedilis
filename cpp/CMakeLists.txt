cmake_minimum_required(VERSION 4.2)
project(aedilis_service LANGUAGES CXX)

# Lorica comes first: it also selects ISO C++23 (not /std:c++latest) for MSVC in this directory and below.
find_package(Lorica CONFIG REQUIRED COMPONENTS boundary)
# portus::postgres needs libpq. Missing libpq fails here instead of skipping the target.
find_package(PostgreSQL REQUIRED)
# Portus links these. Importing them here as well lets lorica_harden_target_tree resolve them from this scope.
find_package(OpenSSL 3.0 REQUIRED)
find_package(Threads REQUIRED)

set(PORTUS_SOURCE_DIR "" CACHE PATH "Path to the Portus cpp source distribution")
if(NOT EXISTS "${PORTUS_SOURCE_DIR}/include/portus/http_static.hpp"
   OR NOT EXISTS "${PORTUS_SOURCE_DIR}/include/portus/postgres.hpp"
   OR NOT EXISTS "${PORTUS_SOURCE_DIR}/include/augur/contract_runtime.hpp")
	message(FATAL_ERROR "Set PORTUS_SOURCE_DIR to a Portus cpp directory with the parts of Aedilis stage 0 "
		"(portus/http_static.hpp, portus/postgres.hpp, augur/contract_runtime.hpp)")
endif()
set(PORTUS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PORTUS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(PORTUS_WITH_POSTGRES ON CACHE STRING "" FORCE)
add_subdirectory("${PORTUS_SOURCE_DIR}" portus-build EXCLUDE_FROM_ALL)

# Warnings and Windows header settings shared by every Aedilis target.
add_library(aedilis_build_settings INTERFACE)
if(MSVC)
	target_compile_options(aedilis_build_settings INTERFACE /W4)
	target_compile_definitions(aedilis_build_settings INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
	target_compile_options(aedilis_build_settings INTERFACE -Wall -Wextra -Wpedantic)
endif()

# Everything except main(), so the tests link the same objects as the service.
add_library(aedilis_core STATIC
	src/auth/authenticated_route.cpp
	src/auth/me_route.cpp
	src/auth/public_keys.cpp
	src/auth/request_token.cpp
	src/auth/token_verifier.cpp
	src/booking_access/audience.cpp
	src/booking_access/audience_store.cpp
	src/booking_access/booking_context.cpp
	src/booking_access/booking_group.cpp
	src/booking_access/request_principal.cpp
	src/cernere/authority_http.cpp
	src/cernere/composite_client.cpp
	src/cernere/composite_credential.cpp
	src/cernere/composite_delegation.cpp
	src/cernere/composite_metadata.cpp
	src/cernere/composite_sessions.cpp
	src/cernere/delegation_digest.cpp
	src/cernere/project_client.cpp
	src/cernere/project_requests.cpp
	src/cernere/vantan_profile.cpp
	src/checkin/attendance.cpp
	src/checkin/attendance_lists.cpp
	src/checkin/attendance_notifier.cpp
	src/checkin/attendance_store.cpp
	src/checkin/attestation.cpp
	src/checkin/attestation_checkin.cpp
	src/checkin/checkin_handlers.cpp
	src/checkin/checkin_policy.cpp
	src/checkin/checkin_routes.cpp
	src/checkin/event_counts.cpp
	src/checkin/exif/heic.cpp
	src/checkin/exif/jpeg.cpp
	src/checkin/exif/photo_exif.cpp
	src/checkin/exif/taken_at.cpp
	src/checkin/exif/tiff.cpp
	src/checkin/gateway_admin.cpp
	src/checkin/gateway_auth.cpp
	src/checkin/gateway_registry.cpp
	src/checkin/gateway_token.cpp
	src/checkin/geo_point.cpp
	src/checkin/gps_admission.cpp
	src/checkin/gps_checkin.cpp
	src/checkin/gps_input.cpp
	src/checkin/gps_photo_store.cpp
	src/checkin/gps_refusal.cpp
	src/checkin/location_statement.cpp
	src/checkin/policy_summary.cpp
	src/checkin/signed_token.cpp
	src/checkin/sliding_window_limiter.cpp
	src/checkin/student_profiles.cpp
	src/facility/facility_cache.cpp
	src/facility/facility_json.cpp
	src/facility/facility_routes.cpp
	src/facility/local_facility_source.cpp
	src/glab/delegated_call.cpp
	src/glab/glab_operation.cpp
	src/glab/glab_replies.cpp
	src/glab/glab_routes.cpp
	src/glab/managed_meet_target.cpp
	src/glab/meeting_permission.cpp
	src/glab/meeting_target.cpp
	src/glab/operation_table.cpp
	src/glab/request_gate.cpp
	src/glab/reservation_target.cpp
	src/http/external_json.cpp
	src/http/form_text.cpp
	src/http/header_text.cpp
	src/http/id_form.cpp
	src/http/node_reply.cpp
	src/http/request_body.cpp
	src/http/request_target.cpp
	src/identity/corpus_manifest.cpp
	src/meet/authorization_target.cpp
	src/meet/authorization_url.cpp
	src/meet/google_account.cpp
	src/meet/google_http.cpp
	src/meet/google_tokens.cpp
	src/meet/meet_answer.cpp
	src/meet/meet_api.cpp
	src/meet/meet_config.cpp
	src/meet/meet_gate.cpp
	src/meet/meet_oauth.cpp
	src/meet/meet_routes.cpp
	src/meet/meet_services.cpp
	src/meet/oauth_cookie.cpp
	src/meet/oauth_handlers.cpp
	src/meet/oauth_state_store.cpp
	src/meet/organizer_store.cpp
	src/meet/redirect_uris.cpp
	src/meet/return_path.cpp
	src/meet/space_handlers.cpp
	src/meet/space_provisioner.cpp
	src/meet/space_store.cpp
	src/meet/token_lifetime.cpp
	src/meetings/actor_resolution.cpp
	src/meetings/body_fields.cpp
	src/meetings/concordia_handoff.cpp
	src/meetings/device_credential.cpp
	src/meetings/device_store.cpp
	src/meetings/discord_client.cpp
	src/meetings/discord_handlers.cpp
	src/meetings/discord_id.cpp
	src/meetings/discord_identity.cpp
	src/meetings/discord_respondent_store.cpp
	src/meetings/facility_booking.cpp
	src/meetings/facility_check.cpp
	src/meetings/failure_name.cpp
	src/meetings/glab_handlers.cpp
	src/meetings/glab_handoff.cpp
	src/meetings/glab_handoff_store.cpp
	src/meetings/google_oauth_config.cpp
	src/meetings/identity_handlers.cpp
	src/meetings/identity_store.cpp
	src/meetings/login_handlers.cpp
	src/meetings/meeting_answer.cpp
	src/meetings/meeting_changes.cpp
	src/meetings/meeting_config.cpp
	src/meetings/meeting_cookies.cpp
	src/meetings/meeting_defaults.cpp
	src/meetings/meeting_guard.cpp
	src/meetings/meeting_handlers.cpp
	src/meetings/meeting_input.cpp
	src/meetings/meeting_pages.cpp
	src/meetings/meeting_plan.cpp
	src/meetings/meeting_routes.cpp
	src/meetings/meeting_sessions.cpp
	src/meetings/meeting_store.cpp
	src/meetings/meeting_view.cpp
	src/meetings/notice_delivery.cpp
	src/meetings/notice_handlers.cpp
	src/meetings/notice_policy.cpp
	src/meetings/notice_queue.cpp
	src/meetings/notice_store.cpp
	src/meetings/operation_policy.cpp
	src/meetings/participation_policy.cpp
	src/meetings/public_handlers.cpp
	src/meetings/request_gate.cpp
	src/meetings/request_rate.cpp
	src/meetings/response_changes.cpp
	src/meetings/response_handlers.cpp
	src/meetings/response_input.cpp
	src/meetings/response_store.cpp
	src/meetings/session_gate.cpp
	src/persistence/database.cpp
	src/persistence/db_error.cpp
	src/persistence/postgres_verify.cpp
	src/persistence/row.cpp
	src/persistence/schema_reference.cpp
	src/persistence/serial_queue.cpp
	src/persistence/sql_parameters.cpp
	src/persistence/sql_session.cpp
	src/persistence/sql_value.cpp
	src/persistence/user_display_cache.cpp
	src/persistence/value_codec.cpp
	src/reservation/booking_request.cpp
	src/reservation/minute_time.cpp
	src/reservation/purpose_text.cpp
	src/reservation/reservation_guard.cpp
	src/reservation/reservation_reads.cpp
	src/reservation/reservation_routes.cpp
	src/reservation/reservation_store.cpp
	src/reservation/reservation_view.cpp
	src/reservation/reservation_writes.cpp
	src/runtime/admin_ids.cpp
	src/runtime/cernere_origin.cpp
	src/runtime/cernere_services.cpp
	src/runtime/console_line_sink.cpp
	src/runtime/database_probe.cpp
	src/runtime/database_url.cpp
	src/runtime/env_bootstrap.cpp
	src/runtime/environment.cpp
	src/runtime/fallback_replies.cpp
	src/runtime/health_body.cpp
	src/runtime/health_route.cpp
	src/runtime/http_server_options.cpp
	src/runtime/http_service.cpp
	src/runtime/listen_port.cpp
	src/runtime/local_time.cpp
	src/runtime/managed_meet.cpp
	src/runtime/meeting_runtime.cpp
	src/runtime/periodic_worker.cpp
	src/runtime/process_environment.cpp
	src/runtime/public_assets.cpp
	src/runtime/runtime_database.cpp
	src/runtime/service_log.cpp
	src/runtime/service_main.cpp
	src/runtime/service_origin.cpp
	src/runtime/service_routes.cpp
	src/runtime/service_settings.cpp
	src/runtime/setting_path.cpp
	src/runtime/small_file.cpp
	src/runtime/startup_banner.cpp
	src/runtime/unhandled_error_guard.cpp
	src/runtime/utf16_text.cpp
	src/runtime/utf8_path.cpp)
target_compile_features(aedilis_core PUBLIC cxx_std_23)
target_include_directories(aedilis_core PUBLIC src)
target_link_libraries(aedilis_core PUBLIC portus::portus portus::postgres PRIVATE Lorica::boundary aedilis_build_settings)

add_executable(aedilis_server src/main.cpp)
target_link_libraries(aedilis_server PRIVATE aedilis_core aedilis_build_settings)
# Hardens the executable and every library it links.
lorica_harden_target_tree(aedilis_server)

include(CTest)
if(BUILD_TESTING)
	add_executable(aedilis_tests
		tests/support/main.cpp
		tests/support/api_call.cpp
		tests/support/booking_tables.cpp
		tests/support/checkin_tables.cpp
		tests/support/ed25519_key.cpp
		tests/support/fake_authority.cpp
		tests/support/fake_delegations.cpp
		tests/support/fake_google.cpp
		tests/support/glab_fixture.cpp
		tests/support/loopback_server.cpp
		tests/support/meet_fixture.cpp
		tests/support/meet_rows.cpp
		tests/support/meeting_commands.cpp
		tests/support/meeting_fixture.cpp
		tests/support/meeting_queries.cpp
		tests/support/meeting_tables.cpp
		tests/support/paseto_signer.cpp
		tests/support/photo_builder.cpp
		tests/auth/authenticated_route_test.cpp
		tests/auth/public_keys_test.cpp
		tests/auth/request_token_test.cpp
		tests/auth/token_verifier_test.cpp
		tests/booking_access/audience_store_test.cpp
		tests/booking_access/audience_test.cpp
		tests/booking_access/booking_context_test.cpp
		tests/booking_access/request_principal_test.cpp
		tests/cernere/composite_client_test.cpp
		tests/cernere/composite_delegation_test.cpp
		tests/cernere/composite_sessions_test.cpp
		tests/cernere/project_client_test.cpp
		tests/cernere/project_requests_test.cpp
		tests/cernere/vantan_profile_test.cpp
		tests/checkin/attendance_lists_test.cpp
		tests/checkin/attendance_notifier_test.cpp
		tests/checkin/attendance_store_test.cpp
		tests/checkin/attestation_checkin_test.cpp
		tests/checkin/attestation_test.cpp
		tests/checkin/checkin_handlers_test.cpp
		tests/checkin/checkin_policy_test.cpp
		tests/checkin/event_counts_test.cpp
		tests/checkin/exif/heic_test.cpp
		tests/checkin/exif/jpeg_test.cpp
		tests/checkin/exif/photo_exif_test.cpp
		tests/checkin/exif/taken_at_test.cpp
		tests/checkin/exif/tiff_test.cpp
		tests/checkin/gateway_admin_test.cpp
		tests/checkin/gateway_registry_test.cpp
		tests/checkin/gateway_token_test.cpp
		tests/checkin/geo_point_test.cpp
		tests/checkin/gps_admission_test.cpp
		tests/checkin/gps_checkin_test.cpp
		tests/checkin/gps_input_test.cpp
		tests/checkin/gps_refusal_test.cpp
		tests/checkin/location_statement_test.cpp
		tests/checkin/signed_token_test.cpp
		tests/checkin/sliding_window_limiter_test.cpp
		tests/checkin/student_profiles_test.cpp
		tests/facility/facility_cache_test.cpp
		tests/facility/facility_json_test.cpp
		tests/facility/facility_routes_test.cpp
		tests/facility/local_facility_source_test.cpp
		tests/glab/managed_meet_target_test.cpp
		tests/glab/meeting_target_test.cpp
		tests/glab/operation_table_test.cpp
		tests/glab/request_gate_test.cpp
		tests/glab/reservation_target_test.cpp
		tests/http/external_json_test.cpp
		tests/http/form_text_test.cpp
		tests/http/header_text_test.cpp
		tests/http/request_body_test.cpp
		tests/http/request_target_test.cpp
		tests/meet/authorization_target_test.cpp
		tests/meet/authorization_url_test.cpp
		tests/meet/google_account_test.cpp
		tests/meet/google_http_test.cpp
		tests/meet/google_tokens_test.cpp
		tests/meet/meet_answer_test.cpp
		tests/meet/meet_api_test.cpp
		tests/meet/meet_config_test.cpp
		tests/meet/oauth_handlers_test.cpp
		tests/meet/organizer_store_test.cpp
		tests/meet/redirect_uris_test.cpp
		tests/meet/return_path_test.cpp
		tests/meet/space_handlers_test.cpp
		tests/meet/space_provisioner_test.cpp
		tests/meet/token_lifetime_test.cpp
		tests/meetings/actor_resolution_test.cpp
		tests/meetings/body_fields_test.cpp
		tests/meetings/concordia_handoff_test.cpp
		tests/meetings/device_credential_test.cpp
		tests/meetings/device_store_test.cpp
		tests/meetings/discord_client_test.cpp
		tests/meetings/discord_handlers_test.cpp
		tests/meetings/discord_id_test.cpp
		tests/meetings/facility_booking_test.cpp
		tests/meetings/facility_check_test.cpp
		tests/meetings/glab_handlers_test.cpp
		tests/meetings/glab_handoff_test.cpp
		tests/meetings/google_oauth_config_test.cpp
		tests/meetings/identity_handlers_test.cpp
		tests/meetings/login_handlers_test.cpp
		tests/meetings/meeting_answer_test.cpp
		tests/meetings/meeting_changes_test.cpp
		tests/meetings/meeting_config_test.cpp
		tests/meetings/meeting_cookies_test.cpp
		tests/meetings/meeting_defaults_test.cpp
		tests/meetings/meeting_handlers_test.cpp
		tests/meetings/meeting_input_test.cpp
		tests/meetings/meeting_plan_test.cpp
		tests/meetings/meeting_sessions_test.cpp
		tests/meetings/meeting_view_test.cpp
		tests/meetings/notice_delivery_test.cpp
		tests/meetings/notice_handlers_test.cpp
		tests/meetings/notice_policy_test.cpp
		tests/meetings/operation_policy_test.cpp
		tests/meetings/participation_policy_test.cpp
		tests/meetings/public_handlers_test.cpp
		tests/meetings/request_rate_test.cpp
		tests/meetings/response_changes_test.cpp
		tests/meetings/response_handlers_test.cpp
		tests/meetings/response_input_test.cpp
		tests/persistence/database_test.cpp
		tests/persistence/postgres_verify_test.cpp
		tests/persistence/sql_parameters_test.cpp
		tests/persistence/value_codec_test.cpp
		tests/reservation/booking_request_test.cpp
		tests/reservation/minute_time_test.cpp
		tests/reservation/purpose_text_test.cpp
		tests/reservation/reservation_change_test.cpp
		tests/reservation/reservation_create_test.cpp
		tests/reservation/reservation_guard_test.cpp
		tests/reservation/reservation_reads_test.cpp
		tests/reservation/reservation_store_test.cpp
		tests/reservation/reservation_view_test.cpp
		tests/runtime/cernere_origin_test.cpp
		tests/runtime/database_url_test.cpp
		tests/runtime/env_bootstrap_test.cpp
		tests/runtime/health_test.cpp
		tests/runtime/local_time_test.cpp
		tests/runtime/periodic_worker_test.cpp
		tests/runtime/service_http_test.cpp
		tests/runtime/service_origin_test.cpp
		tests/runtime/service_output_test.cpp
		tests/runtime/service_settings_test.cpp
		tests/runtime/small_file_test.cpp
		tests/runtime/utf16_text_test.cpp)
	target_include_directories(aedilis_tests PRIVATE tests)
	target_link_libraries(aedilis_tests PRIVATE aedilis_core aedilis_build_settings)
	lorica_harden_target_tree(aedilis_tests)
	add_test(NAME aedilis_tests COMMAND aedilis_tests)
	# Contract observations of the tests stay in the build directory.
	set_tests_properties(aedilis_tests PROPERTIES ENVIRONMENT "VESTIGIUM_LOGS_DIR=${CMAKE_CURRENT_BINARY_DIR}/test-logs")

	# Node is needed only while server/corpus.ts is the original of the manifest (until stage 10).
	find_program(AEDILIS_NODE_EXECUTABLE node REQUIRED)
	add_executable(aedilis_print_corpus_manifest tests/identity/print_corpus_manifest.cpp)
	target_link_libraries(aedilis_print_corpus_manifest PRIVATE aedilis_core aedilis_build_settings)
	lorica_harden_target_tree(aedilis_print_corpus_manifest)
	add_test(NAME aedilis_corpus_manifest_parity COMMAND "${AEDILIS_NODE_EXECUTABLE}"
		"${CMAKE_CURRENT_SOURCE_DIR}/tests/identity/corpus_manifest_parity.mjs"
		"$<TARGET_FILE:aedilis_print_corpus_manifest>")
	if(WIN32)
		# The executables load libpq.dll at run time.
		find_path(AEDILIS_LIBPQ_DLL_DIR NAMES libpq.dll HINTS "${PostgreSQL_LIBRARY_DIRS}/../bin" REQUIRED)
		set_tests_properties(aedilis_tests aedilis_corpus_manifest_parity PROPERTIES
			ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${AEDILIS_LIBPQ_DLL_DIR}")
	endif()
endif()

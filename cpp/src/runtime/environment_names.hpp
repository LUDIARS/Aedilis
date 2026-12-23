#pragma once
// Every environment variable the service reads at startup (runtime.md §6.1). Only these names are copied
// out of the process environment; later stages add the names their areas read (§6.2).
// VESTIGIUM_LOGS_DIR and AUGUR_CONTRACT_LOG_RETENTION_DAYS are read by Portus and the Augur runtime themselves.
#include <array>
#include <string_view>

namespace aedilis::runtime {

inline constexpr std::string_view kEnvCernereBaseUrl = "CERNERE_BASE_URL";
inline constexpr std::string_view kEnvPublicUrl = "AEDILIS_PUBLIC_URL";
inline constexpr std::string_view kEnvProjectClientId = "CERNERE_PROJECT_CLIENT_ID";
inline constexpr std::string_view kEnvProjectClientSecret = "CERNERE_PROJECT_CLIENT_SECRET";	// secret
inline constexpr std::string_view kEnvDatabaseBackend = "AEDILIS_DB_BACKEND";
inline constexpr std::string_view kEnvDatabaseUrl = "AEDILIS_DATABASE_URL";	// carries a password
inline constexpr std::string_view kEnvPort = "AEDILIS_PORT";
inline constexpr std::string_view kEnvDataDir = "AEDILIS_DATA";
inline constexpr std::string_view kEnvFacilities = "AEDILIS_FACILITIES";
inline constexpr std::string_view kEnvAdminIds = "AEDILIS_ADMIN_IDS";
inline constexpr std::string_view kEnvDefaultGatewayUrl = "AEDILIS_DEFAULT_GATEWAY_URL";
inline constexpr std::string_view kEnvGoogleClientId = "AEDILIS_GOOGLE_CLIENT_ID";
inline constexpr std::string_view kEnvGoogleClientSecret = "AEDILIS_GOOGLE_CLIENT_SECRET";	// secret
// Shared with GLab, which signs the groups of a booking request with it. Node reads it for every request.
inline constexpr std::string_view kEnvBookingContextSecret = "GLAB_AEDILIS_CONTEXT_SECRET";	// secret

inline constexpr std::string_view kEnvCheckinMinAssurance = "CHECKIN_MIN_ASSURANCE";
inline constexpr std::string_view kEnvCheckinPasskeyStreakWarn = "CHECKIN_PASSKEY_STREAK_WARN";
inline constexpr std::string_view kEnvMemoriaWebhookUrl = "MEMORIA_WEBHOOK_URL";	// may hold a secret

inline constexpr std::string_view kEnvCernerePublicUrl = "AEDILIS_CERNERE_PUBLIC_URL";
inline constexpr std::string_view kEnvDiscordEnabled = "AEDILIS_DISCORD_ENABLED";
inline constexpr std::string_view kEnvDiscordBotToken = "AEDILIS_DISCORD_BOT_TOKEN";	// secret
inline constexpr std::string_view kEnvDiscordHandoffEnabled = "AEDILIS_DISCORD_HANDOFF_ENABLED";
inline constexpr std::string_view kEnvDiscordGuildId = "AEDILIS_DISCORD_GUILD_ID";
inline constexpr std::string_view kEnvConcordiaUrl = "CONCORDIA_URL";

inline constexpr std::string_view kEnvMeetGlabRedirectUris = "AEDILIS_MEET_GLAB_REDIRECT_URIS";
// The earlier name of the same list, read only while the new one is unset.
inline constexpr std::string_view kEnvMeetExternalRedirectUris = "AEDILIS_MEET_EXTERNAL_REDIRECT_URIS";

inline constexpr std::array<std::string_view, 25> kServiceEnvironmentNames = {
	kEnvCernereBaseUrl,
	kEnvPublicUrl,
	kEnvProjectClientId,
	kEnvProjectClientSecret,
	kEnvDatabaseBackend,
	kEnvDatabaseUrl,
	kEnvPort,
	kEnvDataDir,
	kEnvFacilities,
	kEnvAdminIds,
	kEnvDefaultGatewayUrl,
	kEnvGoogleClientId,
	kEnvGoogleClientSecret,
	kEnvBookingContextSecret,
	kEnvCheckinMinAssurance,
	kEnvCheckinPasskeyStreakWarn,
	kEnvMemoriaWebhookUrl,
	kEnvCernerePublicUrl,
	kEnvDiscordEnabled,
	kEnvDiscordBotToken,
	kEnvDiscordHandoffEnabled,
	kEnvDiscordGuildId,
	kEnvConcordiaUrl,
	kEnvMeetGlabRedirectUris,
	kEnvMeetExternalRedirectUris,
};

}

#include <userver/logging/log.hpp>

#define LOG_INFO_WITH_CLIENT_NAME() LOG_INFO() << "{\"client_name\": \"" << client_name << "\"}" << "; "
#define LOG_INFO_WITH_CLIENT_ID() LOG_INFO() << "{\"client_id\": \"" << client_id << "\"}" << "; "
#define LOG_INFO_WITH_MODEL() LOG_INFO() << "{\"model_name\": \"" << model_name << "\"}" << "; "

#define LOG_INFO_WITH_CLIENT_ID_AND_MODEL() LOG_INFO() << "{\"client_id\": \"" << client_id << "\", \"model\": \"" << model_name << "\"}" << "; "
#define LOG_INFO_WITH_CLIENT_NAME_AND_ID() LOG_INFO() << "{\"client_name\": \"" << client_name << "\", \"client_id\": " << client_id << "}" << "; "
#define LOG_INFO_WITH_MODEL_AND_HOST() LOG_INFO() << "{\"model_name\": \"" << model_name << "\", \"host\": " << host << "}" << "; "
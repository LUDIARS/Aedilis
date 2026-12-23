#include "facility/facility_json.hpp"

#include <utility>

namespace aedilis::facility {

namespace {

std::vector<std::string> strings_in(const portus::Json& items) {
	std::vector<std::string> strings;
	for (const portus::Json& item : items.items()) {
		if (item.is_string()) strings.push_back(item.as_string());
	}
	return strings;
}

Facility read_facility(const portus::Json& entry) {
	Facility facility;
	facility.id = entry.at("id").as_string();
	facility.name = entry.at("name").as_string();
	const portus::Json& location = entry.at("location");
	const portus::Json& capacity = entry.at("capacity");
	const portus::Json& equipment = entry.at("equipment");
	if (location.is_string()) facility.location = location.as_string();
	if (capacity.is_number()) facility.capacity = capacity.as_number();
	if (equipment.is_array()) facility.equipment = strings_in(equipment);
	facility.allows_overlap = entry.at("allowOverlap").as_bool();
	return facility;
}

}

std::vector<Facility> read_facilities(const portus::Json& master) {
	std::vector<Facility> facilities;
	for (const portus::Json& entry : master.items()) {
		if (entry.at("id").is_string() && entry.at("name").is_string()) facilities.push_back(read_facility(entry));
	}
	return facilities;
}

portus::Json facility_json(const Facility& facility, bool allows_overlap) {
	portus::Json json = portus::Json::object({{"id", facility.id}, {"name", facility.name}});
	if (facility.location) json.set("location", *facility.location);
	if (facility.capacity) json.set("capacity", *facility.capacity);
	if (facility.equipment) {
		json.set("equipment", portus::Json::Array(facility.equipment->begin(), facility.equipment->end()));
	}
	json.set("allowOverlap", allows_overlap);
	return json;
}

}

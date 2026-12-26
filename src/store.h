#pragma once
#include "model.h"

namespace Store {

std::string settings_path();
std::string downloads_path();
std::string state_dir();

void load_settings(Settings& s);
void save_settings(const Settings& s);

std::vector<Download> load_downloads();
void save_downloads(const std::vector<Download>& items);
std::vector<Download> parse_downloads(const std::string& data);
std::string serialize_downloads(const std::vector<Download>& items);

bool save_segments(const Download& d);
bool load_segments(Download& d);
void remove_segments(const Download& d);

} // namespace Store

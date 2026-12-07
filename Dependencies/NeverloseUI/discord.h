#pragma once

#include <string>
#include <vector>

void discord_start();
bool discord_ready();
std::string discord_username();
std::vector<unsigned char> discord_take_image();

void discord_stop();

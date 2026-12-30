#pragma once
// State the 1.8.9 protocol translator extracts from packets that have no native 1.2.5 counterpart:
// the sidebar scoreboard (+ team prefixes/suffixes, which servers use to build the lines) and
// player skin URLs from the tab-list "textures" property. Written on the network thread,
// read on the render thread, so everything sits behind one mutex.
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace ServerExtras
{

struct Team
{
	std::string prefix;
	std::string suffix;
	std::set<std::string> players;
};

struct State
{
	std::mutex mutex;
	std::map<std::string, std::string> skinByName;          // player name -> skin URL
	std::map<std::string, std::string> objectiveTitle;      // objective -> display name
	std::map<std::string, std::map<std::string, int>> scores; // objective -> entry -> value
	std::map<std::string, Team> teams;
	std::string sidebarObjective;                           // display slot 1
};

inline State& state()
{
	static State s;
	return s;
}

inline void resetScoreboard()
{
	State& s = state();
	std::lock_guard<std::mutex> lock(s.mutex);
	s.objectiveTitle.clear();
	s.scores.clear();
	s.teams.clear();
	s.sidebarObjective.clear();
}

inline void setSkinUrl(const std::string& name, const std::string& url)
{
	if (name.empty() || url.empty())
		return;
	State& s = state();
	std::lock_guard<std::mutex> lock(s.mutex);
	s.skinByName[name] = url;
}

inline std::string skinUrlFor(const std::string& name)
{
	State& s = state();
	std::lock_guard<std::mutex> lock(s.mutex);
	const auto it = s.skinByName.find(name);
	return it == s.skinByName.end() ? std::string() : it->second;
}

// Minimal base64 decoder (the "textures" property is base64 JSON).
inline std::string base64Decode(const std::string& in)
{
	std::string out;
	int val = 0, bits = -8;
	for (unsigned char ch : in)
	{
		int d;
		if (ch >= 'A' && ch <= 'Z') d = ch - 'A';
		else if (ch >= 'a' && ch <= 'z') d = ch - 'a' + 26;
		else if (ch >= '0' && ch <= '9') d = ch - '0' + 52;
		else if (ch == '+' || ch == '-') d = 62;
		else if (ch == '/' || ch == '_') d = 63;
		else continue;
		val = (val << 6) + d;
		bits += 6;
		if (bits >= 0)
		{
			out.push_back(static_cast<char>((val >> bits) & 0xFF));
			bits -= 8;
		}
	}
	return out;
}

// Pulls the SKIN url out of the decoded textures JSON.
inline std::string skinUrlFromTexturesJson(const std::string& json)
{
	const std::size_t skin = json.find("\"SKIN\"");
	if (skin == std::string::npos)
		return std::string();
	const std::size_t key = json.find("\"url\"", skin);
	if (key == std::string::npos)
		return std::string();
	const std::size_t q1 = json.find('"', json.find(':', key) + 1);
	if (q1 == std::string::npos)
		return std::string();
	const std::size_t q2 = json.find('"', q1 + 1);
	if (q2 == std::string::npos)
		return std::string();
	return json.substr(q1 + 1, q2 - q1 - 1);
}

struct SidebarLine
{
	std::string text;
	int score = 0;
};

// Returns false when no sidebar objective is shown.
inline bool sidebar(std::string& title, std::vector<SidebarLine>& lines)
{
	State& s = state();
	std::lock_guard<std::mutex> lock(s.mutex);
	if (s.sidebarObjective.empty())
		return false;
	const auto scoreIt = s.scores.find(s.sidebarObjective);
	if (scoreIt == s.scores.end())
		return false;
	const auto titleIt = s.objectiveTitle.find(s.sidebarObjective);
	title = titleIt == s.objectiveTitle.end() ? s.sidebarObjective : titleIt->second;
	std::vector<std::pair<std::string, int>> entries(scoreIt->second.begin(), scoreIt->second.end());
	std::stable_sort(entries.begin(), entries.end(),
	                 [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) {
		                 if (a.second != b.second)
			                 return a.second > b.second;
		                 return a.first > b.first;
	                 });
	if (entries.size() > 15)
		entries.resize(15);
	lines.clear();
	for (const auto& entry : entries)
	{
		std::string text = entry.first;
		for (const auto& team : s.teams)
		{
			if (team.second.players.count(entry.first) != 0)
			{
				text = team.second.prefix + entry.first + team.second.suffix;
				break;
			}
		}
		SidebarLine line;
		line.text = text;
		line.score = entry.second;
		lines.push_back(line);
	}
	return true;
}

} // namespace ServerExtras

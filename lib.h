#ifndef __LIB_H__
#define __LIB_H__

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <filesystem>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <unistd.h>
#include <string_view>
#include <termios.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <getopt.h>
#include <cstring>

using namespace std;

#define RED "\033[1;31m"
#define WHT "\033[1;37m"
#define GRN "\033[32m"
#define BLU "\033[34m"
#define RST "\033[0m"
#define WARN "\033[1;38;5;208mWARNING!!\033[0m"
#define ERR "\033[1;31mERROR!!\033[0m"

#define TIME_FMT "%a %b %d %H:%M:%S %Y" // timestamp of a history line

//========================================================//
//                       COMMON                           //
//========================================================//

// relative to $HOME
const string CONF_FILE = "/.config/nvimpp/nvimpp.config";
const string EDIT_FILE = "/.config/nvimpp/editors.config";
const string HIST_FILE = "/.local/share/nvimpp/history_nvim.csv";

// defaults live in lib.cpp, read_config overwrites them
extern unsigned int LIMIT, N_UPDATES, MENU_ROWS;
extern unsigned int HL, BYTES_CHECK;

bool parse_line(const string& line, string& key, string& value);
bool parse_line(const string& line, string& key, long& value);
void read_config(const string& home);
double weight(long deltaTime, double halflife);
void trim_history(const string& file);
bool parse_entry(const string& line, tm& t, string& path, string& raw);
long seconds_since(tm& t, chrono::system_clock::time_point now);

//========================================================//
//                       NVIMI                            //
//========================================================//

struct Data{
  int duration_s;
  int freq;
  float score;
  string cmd;
  string flag;
};

string timeAgo(long dt);
int pickMenu(const vector<Data>& items);
void read_data(const string& file, vector<string>& file_names);
vector<Data> rank_history(const string& file);
void print_stats(const string& file);
void print_history(const string& file);
void open_entry(const Data& e);
void help();
void version();
int print_config(const string& home);

//========================================================//
//                       NVIMPP                           //
//========================================================//

string lower(string s);
void read_editors_config(const string& home, string& editor);
int shell_init(const char* shell);
bool takes_value(const char* arg);
bool find_matches(const string& path, const vector<string>& query);
string find_best(const string& file, const vector<string>& query);
void log_entry(ofstream& out, time_t ts, const string& path, const string& raw);

#endif

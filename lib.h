#ifndef __LIB_H__
#define __LIB_H__

#include <ctime>
#include <iostream>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>
#include <sstream>
#include <unordered_map>
#include <chrono>
#include <iomanip>
#include <termios.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <filesystem>
#include <getopt.h>
#include <cstdlib>
#include <cctype>

using namespace std; 

//NOTE: nvimi functions
struct Data{
  int duration_s;
  int freq;
  float score;
  string cmd;
  string flag;
};

bool parse_line(const string& line, string& key, string& value);
bool parse_line(const string& line, string& key, long& value);
void read_config(string home);
void trim_history(const string& file);
string timeAgo(long dt);
int pickMenu(const vector<Data>& items);
void read_data(string file, vector<string> &file_names);

//NOTE: nvimpp functions

#endif

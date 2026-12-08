#include "lib.h"

//========================================================//
//                       COMMON                           //
//========================================================//

unsigned int LIMIT = 10000; // number of lines kept when the history is trimmed
unsigned int N_UPDATES = 1000; // it means that it trims the db after 1000 calls
unsigned int MENU_ROWS = 15; // max rows of the inline picker list
unsigned int HL = 7*86400; // half-life in seconds
unsigned int BYTES_CHECK = 200*(LIMIT + N_UPDATES); // rough estimate of the bytesize of the file

// split "key = value" on the first '=', drop a trailing "# comment", strip whitespace
bool parse_line(const string& line, string& key, string& value){

  size_t eq = line.find('='); //pos the equal sign
  if(eq == string::npos){
    cerr << WARN << " Key missing or didn't parse. Reverting to default values.\n";
    return false;
  }

  key = line.substr(0, eq);
  value = line.substr(eq + 1);
  value = value.substr(0, value.find('#')); // fix comment at the end of the cmd
  auto strip = [](string& s){ s.erase(remove_if(s.begin(), s.end(), [](unsigned char c){ return isspace(c); }), s.end()); };
  strip(key);
  strip(value);

  //sanity check
  if(key.empty() || value.empty()){
    cerr << WARN << " Empty key or value in '" << line << "', ignored. Reverting to default values.\n";
    return false;
  }

  return true;
}

//parse function overload for long int
bool parse_line(const string& line, string& key, long& value){

  string sval;
  if(!parse_line(line, key, sval))
    return false;
  value = strtol(sval.c_str(), nullptr, 10);

  return true;
}

void read_config(const string& home){

  ifstream in(home + CONF_FILE);
  if(!in.is_open())
    cerr << WARN << " Cannot read config file. Check the path to the config. Reverting to default values.\n";

  string line, key;
  long value;
  unordered_map<string, unsigned int> config;

  while(getline(in, line)){
    size_t beginning = line.find_first_not_of(" \t\r");
    if(beginning == string::npos || line[beginning] == '#') //avoid empty lines and make comments available even with spaces and indentation
      continue;
    if(!parse_line(line, key, value))
      continue;
    if(value <= 0) // not a number, negative or 0: all of them wipe the history, keep the default
      continue;
    config[key] = value;
  }

  //These values HAVE to be different from 0 otherwise will wipe out the history, if false defaults to the default values above
  if(config.count("limit")) LIMIT = config["limit"];
  if(config.count("wait")) N_UPDATES = config["wait"];
  if(config.count("rows")) MENU_ROWS = config["rows"];
  if(config.count("halflife_days")) HL = config["halflife_days"]*86400;
  BYTES_CHECK = 200*(LIMIT + N_UPDATES);
}

double weight(long deltaTime, double halflife){

  return pow(0.5, deltaTime/halflife);
}

//trim the history file
void trim_history(const string& file){

  if(!filesystem::exists(file) || filesystem::file_size(file) <= BYTES_CHECK)
    return; // cheap size check before reading every line

  vector<string> lines;
  ifstream in(file);
  string s;

  while(getline(in, s))
    lines.emplace_back(s);

  in.close();
  if(lines.size() <= LIMIT + N_UPDATES)
    return;

  string tmp = file + ".tmp";
  ofstream out(tmp);

  for(size_t i=lines.size() - LIMIT; i<lines.size(); i++)
    out << lines[i] << "\n";

  out.close();
  filesystem::rename(tmp, file); // atomic: never a half-written history
}

// history line: "date \t path \t raw arguments", false on a malformed line
bool parse_entry(const string& line, tm& t, string& path, string& raw){

  istringstream ss(line);
  t = {};
  path.clear(); // getline leaves them untouched when the line ends early
  raw.clear();
  ss >> get_time(&t, TIME_FMT);
  if(ss.fail())
    return false;
  getline(ss >> ws, path, '\t');
  getline(ss, raw);
  t.tm_isdst = -1; // takes care of Daylight Saving Time

  return true;
}

long seconds_since(tm& t, chrono::system_clock::time_point now){

  return chrono::duration_cast<chrono::seconds>(now - chrono::system_clock::from_time_t(mktime(&t))).count();
}

//========================================================//
//                       NVIMI                            //
//========================================================//

//How long ago was the cmd executed
string timeAgo(long dt){

  if(dt < 0) dt = 0; // future timestamp or clock skew

  // seconds per unit: s, min, h, d, w, mo (30 d), y (365 d)
  const long size[7] = {1, 60, 3600, 86400, 604800, 2592000, 31536000};
  const char* unit[7] = {"s", "min", "h", "d", "w", "mo", "y"};
  int i = 6;

  while(i > 0 && dt < size[i]) i--;

  return to_string(dt / size[i]) + unit[i] + " ago";
}

int pickMenu(const vector<Data>& items){

  if(items.empty()) return -1;

  int tty = open("/dev/tty", O_RDWR); // talk to the terminal directly
  if(tty == -1){
    perror("nvimi: open /dev/tty");
    exit(4);
  }
  termios oldt, raw;
  tcgetattr(tty, &oldt);

  raw = oldt;
  raw.c_lflag &= ~(ICANON | ECHO | ISIG); // keys one at a time, not echoed, Ctrl-C arrives as byte 3 instead of killing us
  raw.c_cc[VMIN] = 1;
  raw.c_cc[VTIME] = 0;

  tcsetattr(tty, TCSANOW, &raw);

  winsize ws;
  ioctl(tty, TIOCGWINSZ, &ws); // get win size
  int n = items.size();
  int h = min({ n, (int)MENU_ROWS, max(1, ws.ws_row - 4) }); // list rows, never more than the screen allows
  int total = h + 3; // + 3 header lines
  int avail = max(4, ws.ws_col - 17); // columns left for the command after "> ", freq, score and gaps

  // reserve the block below the prompt: print the lines (the terminal scrolls if needed), go back up, save the position
  string on = "\033[?25l" + string(total, '\n') + "\033[" + to_string(total) + "A\0337";
  write(tty, on.c_str(), on.size());
  int sel = 0, top = 0;
  char c;

  while(true){
    if(sel < top)
      top = sel;
    if(sel >= top + h)
      top = sel - h + 1; // scroll when the cursor leaves the window

    ostringstream frame;
    frame << "\0338\033[J"; // back to the start of the block and clear everything below it
    frame << "\033[1;32m" << "         NVIMI commands statistics" << "\033[0m\r\n";
    frame << "  \033[1;32m" << setw(4) << "freq" << "  \033[1;31m" << setw(7) << "score" << "  \033[1;37m" << "command" << "\033[0m\r\n"; // legend: same colors and order as the rows

    for(int i=top; i<min(n, top + h); i++){
      string bg = (i == sel ? ";47" : ""); // white background on the selected row
      string name = items[i].cmd + (items[i].flag == "NO_ARG" ? "\033[1;35m  dashboard\033[0m" : "");
      if((int)name.size() > avail) name = "..." + name.substr(name.size() - avail + 3); // keep the tail: the file name is the informative part
      frame << (i == sel ? "\033[0;30;47m> " : "\033[0m  ") << "\033[0;32" << bg << "m" << right << setw(4) << items[i].freq << "  \033[0;31" << bg << "m" << setw(7) << fixed << setprecision(2) << items[i].score << "  \033[0" << (i == sel ? ";30;47" : "") << "m" << name << "\033[0m\r\n";
    }

    string f = frame.str();
    write(tty, f.c_str(), f.size());

    if(read(tty, &c, 1) != 1){ sel = -1; break; }
    if(c == '\n' || c == '\r') break;
    if(c == 'q' || c == 3){ sel = -1; break; } // 3 = Ctrl-C
    if(c == 'k' && sel > 0) sel--;
    if(c == 'j' && sel < n-1) sel++;
    if(c == '\033'){
      char seq[2];
      raw.c_cc[VMIN] = 0;
      raw.c_cc[VTIME] = 1; // wait at most 0.1 s for the rest of an arrow sequence
      tcsetattr(tty, TCSANOW, &raw);

      int k = read(tty, seq, 2);
      raw.c_cc[VMIN] = 1;
      raw.c_cc[VTIME] = 0;
      tcsetattr(tty, TCSANOW, &raw);

      if(k <= 0){ sel = -1; break; } // lone Esc
      if(k == 2 && seq[0] == '['){
        if(seq[1] == 'A' && sel > 0) sel--;
        if(seq[1] == 'B' && sel < n-1) sel++;
      }
    }
  }

  string off = "\0338\033[J\033[?25h"; // erase the menu block and show the cursor again
  write(tty, off.c_str(), off.size());
  tcsetattr(tty, TCSANOW, &oldt); // restore normal terminal behavior
  close(tty);

  return sel;
}

// one name per launch: the path, or "path  dashboard" for a folder
void read_data(const string& file, vector<string>& file_names){

  ifstream in(file);
  string line, path, raw;
  tm t;

  while(getline(in, line)){
    if(!parse_entry(line, t, path, raw))
      continue; // malformed line
    file_names.emplace_back(raw == "NO_ARG" ? path + "  dashboard" : path);
  }
}

// frecency: every launch adds weight(age), a folder opened on the dashboard is a separate entry from a file with the same path
vector<Data> rank_history(const string& file){

  ifstream in(file);
  string line, path, raw;
  tm t;
  auto now = chrono::system_clock::now();
  unordered_map<string, Data> table;

  while(getline(in, line)){
    if(!parse_entry(line, t, path, raw))
      continue;
    bool dash = (raw == "NO_ARG");
    Data& d = table[dash ? path + "\tNO_ARG" : path];
    d.cmd = path;
    d.flag = dash ? "NO_ARG" : "";
    d.duration_s = seconds_since(t, now);
    d.score += weight(d.duration_s, HL);
    d.freq++;
  }

  vector<Data> ranked;
  ranked.reserve(table.size());

  for(auto& [key, d] : table)
    ranked.emplace_back(d);

  stable_sort(ranked.begin(), ranked.end(), [](const Data& a, const Data& b){ return a.score > b.score; });

  return ranked;
}

void print_stats(const string& file){

  vector<string> file_names;
  read_data(file, file_names);

  unordered_map<string, int> count;
  for(auto& f : file_names)
    count[f]++;

  // sort the map by value, I NEED A VECTOR OF PAIRS
  vector<pair<string, int>> ranked(count.begin(), count.end());
  stable_sort(ranked.begin(), ranked.end(), [](auto& a, auto& b){ return a.second > b.second; });

  cout << "         NVIM commands statistics:" << endl;
  cout << "\033[1;32mrank, \033[1;34mfrequency, \033[1;31mcmd\033[0m\n";
  int position = 1;

  for(auto& p : ranked){
    cout << "\033[1;32m" << position << "." << "            \033[1;34m" << p.second << "  \033[1;31m" << p.first << "\033[0m\n";
    position++;
  }

  cout << "\n";
  cout << "Total number of commands: " << file_names.size() << "\n";
  cout << "Total number of unique commands: " << count.size() << "\n";
  cout << "\n";
  cout << "Histogram of the command Frequency\n";
  //TODO: The idea here is to use a function/class to draw a histogram
}

void print_history(const string& file){

  ifstream in(file);
  string line, path, raw;
  tm t;
  auto now = chrono::system_clock::now();

  cout << "          NVIM commands history" << endl;
  cout << "\033[1;32m" << "          Date" << "\033[1;34m" << "               Ago" << "\033[1;31m" << "     Name" << "\033[0m\n";

  while(getline(in, line)){
    if(!parse_entry(line, t, path, raw))
      continue; // malformed line
    long dt = seconds_since(t, now);
    string name = raw == "NO_ARG" ? path + "  dashboard" : raw;
    cout << "\033[0;32m" << put_time(&t, TIME_FMT) << "  \033[0;34m" << setw(9) << timeAgo(dt) << "  \033[0;31m" << name << "\033[0m\n";
  }
}

// relaunch through nvimpp, so the pick is recorded as a new launch
void open_entry(const Data& e){

  if(e.flag == "NO_ARG"){
    if(chdir(e.cmd.c_str()) == -1){ // the dashboard opens in the recorded folder, nvim can't do it by itself (NVIM v0.12.6)
      cerr << "ERROR: Could not change directory to " << e.cmd << endl;
      exit(5);
    }
    execlp("nvimpp", "nvimpp", (char*) nullptr);
    perror("execlp nvimpp");
    exit(127);
  }

  execlp("nvimpp", "nvimpp", e.cmd.c_str(), (char*) nullptr);
  perror(("execlp nvimpp " + e.cmd).c_str());
  exit(127);
}

void help(){

  cout << "Usage: nvimi [options] [mode]\n\n";
  cout << "Modes:\n";
  cout << "  (none)      picker: files ranked by frecency (frequency and recency), Enter opens\n";
  cout << "  stats       files ranked by number of launches\n";
  cout << "  history     every launch with date and time since\n\n";
  cout << "Options:\n";
  cout << "  -h, --help          show this help\n";
  cout << "  -v, --version       show version\n";
  cout << "  -c, --config        show configuration file\n\n";
  cout << "Picker keys:\n";
  cout << "  j / k, Up / Down    move\n";
  cout << "  Enter               open\n";
  cout << "  q, Esc, Ctrl-C      quit\n";
}

void version(){

  cout << RED << R"(
                      /$$                                    /$$$                          /$$               /$$
                     |__/                                   /$$ $$                        |__/              |__/
 /$$$$$$$  /$$    /$$ /$$ /$$$$$$/$$$$   /$$$$$$   /$$$$$$ |  $$$     /$$$$$$$  /$$    /$$ /$$ /$$$$$$/$$$$  /$$
| $$__  $$|  $$  /$$/| $$| $$_  $$_  $$ /$$__  $$ /$$__  $$ /$$ $$/$$| $$__  $$|  $$  /$$/| $$| $$_  $$_  $$| $$
| $$  \ $$ \  $$/$$/ | $$| $$ \ $$ \ $$| $$  \ $$| $$  \ $$| $$  $$_/| $$  \ $$ \  $$/$$/ | $$| $$ \ $$ \ $$| $$
| $$  | $$  \  $$$/  | $$| $$ | $$ | $$| $$  | $$| $$  | $$| $$\  $$ | $$  | $$  \  $$$/  | $$| $$ | $$ | $$| $$
| $$  | $$   \  $/   | $$| $$ | $$ | $$| $$$$$$$/| $$$$$$$/|  $$$$/$$| $$  | $$   \  $/   | $$| $$ | $$ | $$| $$
|__/  |__/    \_/    |__/|__/ |__/ |__/| $$____/ | $$____/  \____/\_/|__/  |__/    \_/    |__/|__/ |__/ |__/|__/
                                       | $$      | $$
                                       | $$      | $$
                                       |__/      |__/
        )" << RST << "\nversion 1.2.0" << "\n";
  cout << "Copyright (C) 2026 RICCARDO MARTELLI\n";
}

int print_config(const string& home){

  ifstream conf(home + CONF_FILE);
  if(!conf.is_open()){
    cerr << WARN << " Cannot read config file. Check the path to the config. Reverting to default values.\n";
    return 1;
  }

  string line;
  while(getline(conf, line))
    cout << line << "\n";

  return 0;
}

//========================================================//
//                       NVIMPP                           //
//========================================================//

// shell side of the Alt+Enter binding: appends --find to an nvimpp/nvim line and runs it
const char* BASH_INIT = R"BASH(
if [[ $- == *i* ]]; then
    _nvimpp_alt(){
        [[ $READLINE_LINE == nvimpp\ * ]] || [[ $READLINE_LINE == nvim\ * ]] && READLINE_LINE+=" --find"
        READLINE_POINT=${#READLINE_LINE}
    }
    bind -x '"\C-x\C-f": _nvimpp_alt'
    bind '"\e\C-m": "\C-x\C-f\C-m"'
    bind '"\e[13;3u": "\C-x\C-f\C-m"'
fi
)BASH";

const char* ZSH_INIT = R"ZSH(
_nvimpp_alt(){
    [[ $BUFFER == nvimpp\ * ]] || [[ $BUFFER == nvim\ * ]] && BUFFER+=" --find"
    zle accept-line
}
zle -N _nvimpp_alt
bindkey '^[^M' _nvimpp_alt
bindkey '^[[13;3u' _nvimpp_alt
)ZSH";

// Neovim flags whose next argument is a value, not a file
const char* VALUE_FLAGS[] = {"-c", "--cmd", "-u", "-i", "-t", "-q", "-s", "-w", "-W", "-S", "--listen", "--startuptime"};

string lower(string s){

  transform(s.begin(), s.end(), s.begin(), ::tolower);

  return s;
}

void read_editors_config(const string& home, string& editor){

  editor = "nvim"; //default mode
  ifstream in(home + EDIT_FILE);
  if(!in.is_open())
    cerr << WARN << " Cannot read config file. Check the path to the config. Reverting to default values.\n";

  string line, key, value;

  while(getline(in, line)){
    size_t beginning = line.find_first_not_of(" \t\r");
    if(beginning == string::npos || line[beginning] == '#') //avoid empty lines and make comments available even with spaces and indentation
      continue;
    if(parse_line(line, key, value) && key == "editor")
      editor = lower(value) == "vim" ? "vim" : "nvim";
  }
}

int shell_init(const char* shell){

  if(strcmp(shell, "bash") == 0)
    cout << BASH_INIT;
  else if(strcmp(shell, "zsh") == 0)
    cout << ZSH_INIT;
  else{
    cerr << "unsupported shell: " << shell << "\n";
    return 1;
  }

  return 0;
}

bool takes_value(const char* arg){

  for(const char* f : VALUE_FLAGS)
    if(strcmp(arg, f) == 0)
      return true;

  return false;
}

// query words in order along the path, the last one inside the file name
bool find_matches(const string& path, const vector<string>& query){

  size_t pos = 0;
  string appo = lower(path);

  for(const string& elem : query){
    pos = appo.find(lower(elem), pos);
    if(pos == string::npos)
      return false;
    pos += elem.size();
  }

  string name = lower(filesystem::path(path).filename().string());

  return name.find(lower(query.back())) != string::npos;
}

// highest frecency path in the history that matches the query and still exists, basically nvimi
string find_best(const string& file, const vector<string>& query){

  ifstream in(file);
  string line, path, raw, best;
  tm t;
  auto now = chrono::system_clock::now();
  unordered_map<string, double> score;

  while(getline(in, line)){
    if(!parse_entry(line, t, path, raw) || raw == "NO_ARG")
      continue; // malformed, or a folder instead of a file
    score[path] += weight(seconds_since(t, now), HL);
  }

  double top = -1;

  for(auto& [p, s] : score){
    if(s > top && find_matches(p, query) && filesystem::exists(p)){
      top = s;
      best = p;
    }
  }

  return best;
}

void log_entry(ofstream& out, time_t ts, const string& path, const string& raw){

  out << put_time(localtime(&ts), TIME_FMT) << "\t" << path << "\t" << raw << "\n";
}

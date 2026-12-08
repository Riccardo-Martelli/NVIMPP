#include "lib.h"

int main(int argc, char **argv){
  //NOTE: what if one wants vim? so the stats are for vim and nvim, mhh no fells like if une changes the command is better
  // to have access to the same dataset. maybe a flag that signals that the user used vim rhather than nvim or viceversa
  //NOTE: multiple files should count as multiple files not one

  // shell init, printed into bashrc / zshrc
  if(argc == 3 && strcmp(argv[1], "--init") == 0)
    return shell_init(argv[2]);

  // finding home
  const char* env = getenv("HOME");
  if(!env){
    cerr << "HOME not set. You need to properly set home before using this program." << endl;
    exit(1);
  }
  string home = env;
  string hist_file = home + HIST_FILE;
  string default_cmd;

  read_config(home);
  read_editors_config(home, default_cmd);
  trim_history(hist_file);

  time_t timestamp;
  time(&timestamp); // current time of usage

  //write to storage
  ofstream history_file(hist_file, ios_base::app);
  if(!history_file.is_open()){
    cerr << "ERROR: Could not open history file for writing." << endl;
    exit(1);
  }

  // dashboard call no argument
  if(argc < 2){
    log_entry(history_file, timestamp, filesystem::current_path().string(), "NO_ARG");
    history_file.close();
    char *args[] = {default_cmd.data(), nullptr};
    execvp(default_cmd.c_str(), args);
    perror(("execvp " + default_cmd).c_str());
    exit(127);
  }

  // saves the argument and checks for the '-' or '--'
  string appo_string, best;
  vector<char*> total_arg;
  total_arg.reserve(argc + 2);
  total_arg.emplace_back(nullptr); // overwritten with the editor name
  vector<string> file_name;
  bool only_files = false, search_mode = false;

  for(int i=1; i<argc; i++){
    if(argv[i][0] == '\0') // empty argument then argv[i][0] is the closing '\0' so is safe
      continue;
    if(strcmp(argv[i], "--vim") == 0){
      default_cmd = "vim";
      continue;
    }
    if(strcmp(argv[i], "--find") == 0){
      search_mode = true;
      continue;
    }

    total_arg.emplace_back(argv[i]);
    if(only_files){
      file_name.emplace_back(argv[i]);
      continue;
    }
    if(strcmp(argv[i], "--") == 0){
      only_files = true;
      continue;
    }
    if(takes_value(argv[i]) && i+1 < argc){ // pass the value on, never record it as a file
      total_arg.emplace_back(argv[++i]);
      continue;
    }
    if(argv[i][0] == '-' || argv[i][0] == '+')
      continue; // flag or +cmd

    file_name.emplace_back(argv[i]);
  }

  if(search_mode){
    if(file_name.empty()){
      cerr << "nvimpp: --find needs a query\n";
      exit(1);
    }
    best = find_best(hist_file, file_name);
    if(best.empty()){
      cerr << "nvimpp: no match for the query\n";
      exit(1);
    }
    // drop the query words from the Neovim arguments and keep the flags
    total_arg.erase(remove_if(total_arg.begin() + 1, total_arg.end(), [&](char* a){ return find(file_name.begin(), file_name.end(), string(a)) != file_name.end(); }), total_arg.end());
    total_arg.emplace_back(best.data());
    file_name = {best};
  }

  total_arg[0] = default_cmd.data(); // set the name of the program to open

  for(size_t i=1; i<total_arg.size() - 1; i++){
    appo_string += total_arg[i];
    appo_string += " ";
  }

  appo_string += total_arg[total_arg.size() - 1];

  // no file: record the current folder as a dashboard launch, otherwise one line per file
  if(file_name.empty())
    log_entry(history_file, timestamp, filesystem::current_path().string(), "NO_ARG");
  else
    for(const string& f : file_name)
      log_entry(history_file, timestamp, filesystem::weakly_canonical(filesystem::current_path() / f).string(), appo_string);

  history_file.close();
  total_arg.emplace_back(nullptr); //expected by execvp

  execvp(default_cmd.c_str(), total_arg.data());
  perror(("execvp " + default_cmd).c_str());
  exit(127);
}

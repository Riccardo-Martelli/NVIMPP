#include "lib.h"

//NOTE: the default implementation is the scoring.

int main(int argc, char **argv){

  // finding home
  const char* env = getenv("HOME");
  if(!env){
    cerr << "HOME not set. You need to properly set home before using this program.\n";
    exit(1);
  }
  string home = env;
  string db_file = home + HIST_FILE;

  static option long_opts[] = {
    {"help", no_argument, nullptr, 'h'},
    {"version", no_argument, nullptr, 'v'},
    {"config", no_argument, nullptr, 'c'},
    {nullptr, 0, nullptr, 0}
  };
  int opt;

  while((opt = getopt_long(argc, argv, "hvc", long_opts, nullptr)) != -1){
    switch(opt){
      case 'h': help(); exit(0);
      case 'v': version(); exit(0);
      case 'c': exit(print_config(home));
      default: // getopt already printed "invalid option"
        cerr << "Try 'nvimi --help'.\n";
        exit(1);
    }
  }

  read_config(home);

  if(argc > 2){
    cerr << "ERROR! too many arguments.\n";
    exit(1);
  }

  string_view mode = argc == 2 ? argv[1] : "";
  if(argc == 2 && mode != "stats" && mode != "history"){
    cerr << ERR << " Invalid argument: " << mode << endl;
    cerr << "Usage: " << argv[0] << " [stats|history]\n";
    exit(1);
  }
  if(argc < 2)
    cout << "\nReading file from : " << db_file << endl;

  if(!filesystem::exists(db_file)){
    cerr << ERR << " The file " << db_file << " does not exist.\nPlease make sure you have the correct path and that the file is present." << endl;
    exit(1);
  }

  if(mode == "stats")
    print_stats(db_file);
  else if(mode == "history")
    print_history(db_file);
  else{ // DEFAULT BEHAVIOR: frecency picker
    trim_history(db_file);
    vector<Data> items = rank_history(db_file);
    int index = pickMenu(items);
    if(index >= 0)
      open_entry(items[index]);
  }

  return 0;
}

uint8 STANDBY=0
uint8 STARTING=1
uint8 RUNNING=2
uint8 STOPPING=3
uint8 ERROR=4

builtin_interfaces/Time stamp

string process_name

uint8 state
bool desired_running
bool control_valid

uint64 revision
uint64 run_id

int32 pid

bool exit_status_valid
int32 exit_code
int32 term_signal

string message
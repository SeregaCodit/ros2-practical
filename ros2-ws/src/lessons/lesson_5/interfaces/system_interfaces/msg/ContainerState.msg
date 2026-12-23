uint8 UNKNOWN=0
uint8 STOPPED=1
uint8 STARTING=2
uint8 RUNNING=3
uint8 STOPPING=4
uint8 ERROR=5

builtin_interfaces/Time stamp

string container_name
uint8 state

bool desired_running
bool control_valid

uint64 revision
uint64 run_id

uint32 expected_components
bool inventory_valid

string[] loaded_nodes
uint64[] component_ids

string message
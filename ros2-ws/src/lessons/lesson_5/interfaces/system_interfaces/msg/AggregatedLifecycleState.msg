std_msgs/Header header

uint8 INITIALIZING=0
uint8 CONFIGURING=1
uint8 INACTIVE=2
uint8 ACTIVATING=3
uint8 ACTIVE=4
uint8 DEACTIVATING=5
uint8 ERROR=6

uint8 manager_state

bool desired_active
bool control_valid

string last_error

ManagedLifecycleNodeState[] nodes
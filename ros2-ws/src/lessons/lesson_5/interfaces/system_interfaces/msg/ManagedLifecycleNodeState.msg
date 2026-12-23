# FQN of managed node
string node_name
# last ensured state recived from GetStae
lifecycle_msgs/State state
# is current state recived
bool reachable
# time if the last successful GetState response
builtin_interfaces/Time last_update
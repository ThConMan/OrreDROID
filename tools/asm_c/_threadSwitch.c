unsigned int colo_gsthread_switch(unsigned int r3, unsigned int r5);
unsigned int _threadSwitch(unsigned int r3, unsigned int r4, unsigned int r5) { (void)r4; return colo_gsthread_switch(r3, r5); }

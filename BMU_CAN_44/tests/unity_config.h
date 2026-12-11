#ifndef UNITY_CONFIG_H
#define UNITY_CONFIG_H
#ifdef CAN_TARGET_TEST
void Test_PutChar(int c);
#define UNITY_OUTPUT_CHAR(c) Test_PutChar(c)
#define UNITY_OUTPUT_FLUSH() ((void)0)
#endif
#endif

#include"runner.h"

#ifdef _WIN32
   #include<stdio.h>
   #include<fcntl.h>
   #include<io.h>
   #include<unistd.h>
   #include<windows.h>
#endif

int main(int argc, char **argv)
{
   #ifdef _WIN32
      // For windows builds: force binary input+output, and assume
      // console output code page to be UTF-8.
      setmode(STDIN_FILENO, O_BINARY);
      setmode(STDOUT_FILENO, O_BINARY);
      SetConsoleOutputCP(CP_UTF8);
   #endif

   return stutter::Main(argc, argv, std::cin, std::cout);
}

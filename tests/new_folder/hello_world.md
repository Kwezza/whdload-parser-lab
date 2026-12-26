# Hello World Program

This program prompts the user to enter their name and then prints a greeting message.

## Code Explanation

1. **Include Headers**
   ```c
   #include <exec/types.h>
   #include <proto/dos.h>
   ```
   These headers are necessary for using Amiga-specific functions.

2. **Main Function**
   ```c
   int main() {
       char userName[256]; // Declare a character array to store the user's name
       printf("Enter your name: "); // Prompt the user to enter their name
       gets(userName); // Read the user's input and store it in userName
       printf("Hello, %s!
", userName); // Print "Hello" followed by the user's name
       return 0; // Return 0 to indicate successful execution
   }
   ```
   - The `main` function is the entry point of the program.
   - A character array `userName` is declared to store the user's input.
   - `printf("Enter your name: ");` prompts the user to enter their name.
   - `gets(userName);` reads the user's input and stores it in `userName`.
   - `printf("Hello, %s!
", userName);` prints a greeting message using the user's name.
   - The function returns 0 to indicate successful execution.
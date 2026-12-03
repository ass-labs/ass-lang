#ifndef __UTILS_TEXT_H__
#define __UTILS_TEXT_H__

#define RED "\033[1;31m"
#define YELLOW "\033[1;33m"
#define CYAN "\033[1;36m"
#define RESET "\033[0m"

#define rgb_fg(style, RGB) "\e[" style ";38;2;" RGB "m"
#define rgb_bg(style, RGB) "\e[" style ";48;2;" RGB "m"

#endif

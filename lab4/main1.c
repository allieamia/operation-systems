#include "library.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

prime_count_func prime_count;
gcd_func gcd;

int main(void){
	int command;
	int a, b;
	while(scanf("%d", &command) == 1){
		if(command == 1){
			if(scanf("%d%d", &a, &b) != 2){
				const char msg[] = "Некорректные аргументы.\n";
				write(STDERR_FILENO, msg, sizeof(msg)-1);
				return EXIT_FAILURE;
			}
			if(a<=0 || b<a){
				const char msg[] = "Некорректный отрезок.\n";
				write(STDERR_FILENO, msg, sizeof(msg)-1);
				return EXIT_FAILURE;
			}
			printf("%d\n", prime_count(a, b));
		}
		else if (command == 2){
			if(scanf("%d%d", &a, &b) != 2){
				const char msg[] = "Некорректные аргументы.\n";
				write(STDERR_FILENO, msg, sizeof(msg)-1);
				return EXIT_FAILURE;
			}
			if(a<0 || b<0){
				const char msg[] = "Нужны натуральные числа.\n";
				write(STDERR_FILENO, msg, sizeof(msg)-1);
				return EXIT_FAILURE;
			}
			printf("%d\n", gcd(a, b));
		}
		else{
			const char msg[] = "Неизвестная команда: выберите '1' или '2'.\n";
			write(STDERR_FILENO, msg, sizeof(msg)-1);
		}
	}
	return 0;
}
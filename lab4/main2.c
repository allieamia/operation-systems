#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <dlfcn.h>
#include "library.h"

static prime_count_func *prime_count;
static gcd_func *gcd;

static int func_impl_stub(int a, int b) {
    (void)a;
    (void)b;
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;

    int current = 1;

    void *library = argc > 2
        ? dlopen(argv[1], RTLD_LOCAL | RTLD_NOW)
        : NULL;

    if (argc > 2 && library != NULL) {
        prime_count = dlsym(library, "prime_count");
        if (prime_count == NULL) {
            const char msg[] = "Не найдена функция prime_count.\n";
            write(STDERR_FILENO, msg, sizeof(msg)-1);
            prime_count = func_impl_stub;
        }

        gcd = dlsym(library, "gcd");
        if (gcd == NULL) {
            const char msg[] = "Не найдена функция gcd.\n";
            write(STDERR_FILENO, msg, sizeof(msg)-1);
            gcd = func_impl_stub;
        }
    } else {
        const char msg[] = "Ошибка загрузки библиотеки или аргументов.\n";
        write(STDERR_FILENO, msg, sizeof(msg)-1);
        return EXIT_FAILURE;
    }

    int command;
    int a, b;

    while (scanf("%d", &command) == 1) {
        if (command == 0) {
            int next = 3 - current;

            void *new_library = dlopen(argv[next],
                                      RTLD_LOCAL | RTLD_NOW);

            if (new_library != NULL) {
                dlclose(library);
                library = new_library;
                current = next;

                prime_count = dlsym(library, "prime_count");
                if (prime_count == NULL) {
                    const char msg[] = "Не найдена функция prime_count.\n";
                    write(STDERR_FILENO, msg, sizeof(msg)-1);
                    prime_count = func_impl_stub;
                }

                gcd = dlsym(library, "gcd");
                if (gcd == NULL) {
                    const char msg[] = "Не найдена функция gcd.\n";
                    write(STDERR_FILENO, msg, sizeof(msg)-1);
                    gcd = func_impl_stub;
                }

                printf("Загружена библиотека %s\n", argv[current]);
            } else {
                const char msg[] = "Ошибка переключения библиотеки.\n";
                write(STDERR_FILENO, msg, sizeof(msg)-1);
            }
        }
        else if (command == 1) {
            if (scanf("%d%d", &a, &b) != 2) {
                const char msg[] = "Некорректные аргументы.\n";
                write(STDERR_FILENO, msg, sizeof(msg)-1);
                dlclose(library);
                return EXIT_FAILURE;
            }

            if (a <= 0 || b < a) {
                const char msg[] = "Некорректный отрезок.\n";
                write(STDERR_FILENO, msg, sizeof(msg)-1);
                return EXIT_FAILURE;
            }

            printf("%d\n", prime_count(a, b));
        }
        else if (command == 2) {
            if (scanf("%d%d", &a, &b) != 2) {
                const char msg[] = "Некорректные аргументы.\n";
                write(STDERR_FILENO, msg, sizeof(msg)-1);
                dlclose(library);
                return EXIT_FAILURE;
            }

            if (a <= 0 || b <= 0) {
                const char msg[] = "Ожидались натуральные числа.\n";
                write(STDERR_FILENO, msg, sizeof(msg)-1);
                return EXIT_FAILURE;
            }

            printf("%d\n", gcd(a, b));
        }
        else {
            const char msg[] = "Неизвестная команда: выберите 0, 1 или 2.\n";
            write(STDERR_FILENO, msg, sizeof(msg)-1);
        }
    }

    if (library) {
        dlclose(library);
    }
}

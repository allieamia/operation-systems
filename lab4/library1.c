#include "library.h"
int prime_count(int a, int b){
	int count = 0;
	for(int i = a; i <=b; ++i){
		if(i<2) continue;
		int is_prime = 1;
		for(int j = 2; j<i; ++j){
			if (i%j == 0){
				is_prime = 0;
				break;
			}
		}

		count += is_prime;
	}
	return count;
}

int gcd(int a, int b){
	while(b!=0){
		int newv = a%b;
		a = b;
		b = newv;
	}
	return a;
}
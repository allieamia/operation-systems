#include <stdlib.h>
#include "library.h"

int prime_count(int a, int b){
	if(b<2 || a>b) return 0;
	char *compnum = calloc((size_t)b+1, sizeof(char));
	if(compnum == NULL) return -1;
	for(int i=2; i<=b/i; ++i){
		if(!compnum[i]){
			for (long long j = (long long)i*i; j<=b; j+=i){
				compnum[j] = 1;
			}
		}
	}
	
	int count = 0;
	for (int i = (a<2 ? 2 : a); i <=b; ++i){
		if (!compnum[i]) ++count;
	}

	free(compnum);
	return count;
}

int gcd(int a, int b){
	int min = (a<b) ? a : b;
	int res = 1;
	for(int i = 1; i <=min; ++i){
		if (a%i == 0 && b%i == 0) res = i;
	}
	return res;
}
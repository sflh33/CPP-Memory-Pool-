#include "00. head file.hpp"
#include "SGI_STL_recode.hpp"

int main() {
    std::vector<int , MyAllocator<int>> vec;
    for(int i = 0 ; i < 100 ;  ++ i) {
        vec.push_back(rand() % 1000 + i);
    }

    for(int i : vec) {
        std::cout << i << " ";
    }
    std::cout << std::endl;
    return 0; 
}
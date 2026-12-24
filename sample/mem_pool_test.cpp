#include "ko_mem_pool.h"
#include <iostream>
#include <string>
#include <vector>

struct UserData {
    std::string str_data;
    size_t      num_data;
};

int main() {
    const size_t MAX_POOL = 10;
    KoMemPool<UserData, MAX_POOL> mem_pool;
    if(!mem_pool.InitMemPool()) {
        std::cerr << "InitMemPool failed\n";
        return 1;
    }
    std::vector<UserData*> vec_other_usages;
    for(size_t i = 0; i < MAX_POOL; i++) {
        UserData* user_data = mem_pool.GetFromMemPool();
        if(user_data == nullptr) {
            std::cerr << "GetFromMemPool failed\n";
            break;
        }
        user_data->str_data = std::to_string(i);
        user_data->num_data = i;
        vec_other_usages.push_back(user_data);
    }
    //used elsewhere via vec_other_usages.
    std::cout << "all usages done, put back data\n";
    for(UserData* user_data : vec_other_usages) {
        mem_pool.PutBackMemPool(user_data);
    }
    //debug pool : objects are reused in LIFO order and keep their old values
    for(size_t i = 0; i < vec_other_usages.size(); i++) {
        vec_other_usages[i] = mem_pool.GetFromMemPool();
        std::cout << vec_other_usages[i]->str_data
            << "," << vec_other_usages[i]->num_data << "\n";
    }
    for(UserData* user_data : vec_other_usages) {
        mem_pool.PutBackMemPool(user_data);
    }
    //handle : put back automatically at the end of the scope
    {
        auto handle = mem_pool.GetHandleFromMemPool();
        if(handle) {
            handle->str_data = "handle";
            std::cout << handle->str_data
                << ", pool size=" << mem_pool.GetSize() << "\n";
        }
    }
    std::cout << "after scope, pool size=" << mem_pool.GetSize() << "\n";
    return 0;
}

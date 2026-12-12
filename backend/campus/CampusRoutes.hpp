#pragma once
#include "CampusService.hpp"
#include "../auth/AuthRoutes.hpp"
namespace printora {
class PrintQueueManager;
std::vector<std::int64_t> readNotificationClear(const crow::request& request);
CampusFilter readCampusFilter(const crow::request& request);
void registerCampusRoutes(crow::SimpleApp& app,AuthRoutes& auth,UserRepository& users,
                          CampusService& campus,PrintQueueManager& orders);
}

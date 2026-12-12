#pragma once

#include <crow.h>

namespace printora {

class PrintQueueManager;
class AuthRoutes;
class CampusService;

void registerStudentRoutes(crow::SimpleApp& app, PrintQueueManager& orders, AuthRoutes& auth, CampusService& campus);

}

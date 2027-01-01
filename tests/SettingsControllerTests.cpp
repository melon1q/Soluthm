#include "../src/SettingsController.h"
#include <iostream>
#include <stdexcept>
int main() {
    try {
        std::map<int, int> actual{{1012,240},{1013,4},{1040,50},{1042,100}};
        unsigned saves = 0, applications = 0;
        bms::SettingsController controller([&](int id) { return actual[id]; }, [&](int id, int value, std::wstring& error) {
            ++applications;
            if (id == 1042) { error = L"Simulated device rejection"; return false; }
            actual[id] = value; return true;
        }, [&] { ++saves; });
        auto require = [](bool value, const char* message) { if (!value) throw std::runtime_error(message); };
        require(controller.set(1040, 150).value == 100, "percentage clamping failed");
        require(controller.set(1262, 11).value == 11 && actual[1013] == 11, "summary did not resolve to the original setting");
        require(controller.set(1266,3).value==3&&actual[1049]==3,"summary accuracy limit not synchronized");
        require(!controller.set(1049,-1).applied&&!controller.set(1049,5).applied,"invalid accuracy limit accepted");
        const auto before = saves;
        require(!controller.set(1012, 1501).applied && !controller.set(9999, 1).applied && saves == before, "invalid commands were saved");
        const auto rejected = controller.set(1042, 10);
        require(!rejected.applied && rejected.value == 100 && !rejected.error.empty() && saves == before, "device failure changed or persisted actual state");
        const auto oldApplications = applications;
        require(controller.enqueue(1012, 144) && actual[1012] == 240 && applications == oldApplications, "enqueue applied during event dispatch");
        const auto result = controller.drain();
        require(result.size() == 1 && result[0].applied && actual[1012] == 144, "queued command did not apply on drain");
        require(controller.enqueue(1012, 400), "queue failed"); controller.clearPending(); controller.drain();
        require(actual[1012] == 144, "cancelled queued command ran");
        const auto snapshot = controller.snapshot(); require(snapshot.at(1012) == 144 && snapshot.at(1013) == 11, "snapshot differs from actual state");
        for(int condition=0;condition<4;++condition)require(controller.set(1052,condition).applied&&controller.snapshot().at(1052)==condition,"timing hint condition failed");
        require(!controller.set(1052,-1).applied&&!controller.set(1052,4).applied,"invalid timing hint condition accepted");
        for(int fix=0;fix<=5;++fix)require(controller.set(1290,fix).applied&&controller.snapshot().at(1290)==fix,"HI-SPEED FIX mode failed");
        require(!controller.set(1290,-1).applied&&!controller.set(1290,6).applied,"invalid HI-SPEED FIX accepted");
        require(controller.set(1291,60).applied&&controller.set(1291,120).applied&&controller.snapshot().at(1291)==120,"select FPS failed");
        require(!controller.set(1291,144).applied&&!controller.set(1291,-1).applied,"select FPS other than monitor/60/120 accepted");
        require(controller.set(1291,0).applied&&controller.set(1291,120).applied,"monitor-rate select FPS failed");
        for(int option=0;option<=11;++option)require(controller.set(1295,option).applied&&controller.snapshot().at(1295)==option,"lane option failed");
        require(!controller.set(1295,-1).applied&&!controller.set(1295,12).applied,"invalid lane option accepted");
        for(int option=0;option<=11;++option)require(controller.set(1297,option).applied&&controller.snapshot().at(1297)==option,"2P lane option failed");
        require(!controller.set(1297,-1).applied&&!controller.set(1297,12).applied,"invalid 2P lane option accepted");
        require(controller.set(1296,0).applied&&controller.snapshot().at(1296)==0&&controller.set(1296,1).applied&&controller.snapshot().at(1296)==1,"start wait toggle failed");
        require(!controller.set(1296,-1).applied&&!controller.set(1296,2).applied,"invalid start wait accepted");
        for (int id : {1316, 1317}) {
            require(controller.set(id, 1).applied && controller.snapshot().at(id) == 1, "gameplay toggle did not enable");
            require(controller.set(id, 0).applied && controller.snapshot().at(id) == 0, "gameplay toggle did not disable");
            require(!controller.set(id, 2).applied, "invalid gameplay toggle accepted");
        }
        for (int hz : {125, 250, 500, 1000})
            require(controller.set(1318, hz).applied && controller.snapshot().at(1318) == hz, "controller polling rate did not apply");
        require(!controller.set(1318, 0).applied && !controller.set(1318, 2000).applied, "invalid controller polling rate accepted");
        require(controller.set(1320, 300).value == 300 && controller.snapshot().at(1320) == 300, "green number did not apply");
        require(controller.set(1320, -1).value == 0 && controller.set(1320, 2001).value == 2000, "green number left 0 to 2000");
        for (int id = 1321; id <= 1324; ++id)
            require(controller.set(id, 1).applied && controller.snapshot().at(id) == 1 && controller.set(id, 0).applied &&
                !controller.set(id, 2).applied, "play tool toggle failed");
        for(int option=0;option<=4;++option)require(controller.set(1305,option).applied&&controller.snapshot().at(1305)==option,"DP option failed");
        require(!controller.set(1305,-1).applied&&!controller.set(1305,5).applied,"invalid DP option accepted");
        for(int mode=0;mode<=4;++mode)require(controller.set(1306,mode).applied&&controller.snapshot().at(1306)==mode,"gauge auto shift failed");
        require(!controller.set(1306,-1).applied&&!controller.set(1306,5).applied,"invalid gauge auto shift accepted");
        for(int bottom=0;bottom<=2;++bottom)require(controller.set(1307,bottom).applied&&controller.snapshot().at(1307)==bottom,"bottom gauge failed");
        require(!controller.set(1307,-1).applied&&!controller.set(1307,3).applied,"invalid bottom gauge accepted");
        for(int mode=0;mode<=3;++mode)require(controller.set(1347,mode).applied&&controller.snapshot().at(1347)==mode,"BGA output mode failed");
        require(!controller.set(1347,-1).applied&&!controller.set(1347,4).applied,"invalid BGA output mode accepted");
        require(controller.set(1351,1).applied&&controller.snapshot().at(1351)==1&&controller.set(1351,0).applied&&
            controller.snapshot().at(1351)==0&&!controller.set(1351,2).applied,"key count retention option failed");
        for(int mode=0;mode<=2;++mode)require(controller.set(1352,mode).applied&&controller.snapshot().at(1352)==mode,"adaptive mode failed");
        require(!controller.set(1352,-1).applied&&!controller.set(1352,3).applied,"invalid adaptive mode accepted");
        require(controller.set(1353,55).value==55&&controller.snapshot().at(1353)==55&&controller.set(1353,-1).value==0&&controller.set(1353,101).value==100,"adaptive strength left 0 to 100");
        for(int id=1354;id<=1360;++id)require(controller.set(id,1).applied&&controller.snapshot().at(id)==1&&controller.set(id,0).applied&&!controller.set(id,2).applied,"adaptive factor failed");
        std::cout << "Settings controller: units, validation, summary mapping, failures, persistence and deferred commands passed.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}

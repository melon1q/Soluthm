#pragma once
#include "Lr2Parser.h"
#include "../../SystemSoundSet.h"
#include <string_view>

// LR2 sound set (.lr2ss, #INFORMATION type 10): lines like "#SELECT,LR2files\Bgm\*\select.wav", with
// CUSTOMFILE choosing the '*'. Events Soluthm lacks (EXSELECT, EXDECIDE, SCREENSHOT, MINE) are ignored.
namespace soluthm::skin::lr2 {
using SoundSetFiles=decltype(bms::SystemSoundFolders::set);

inline SoundSetFiles readSoundSet(const std::filesystem::path& file,const SkinChoices& choices={}) {
    SoundSetFiles files{};
    if(file.empty())return files;
    Options options;
    options.screen=ScreenType::SoundSet;
    options.choices=choices;
    const auto result=parse(file,options);
    if(!result)return files;
    constexpr std::pair<std::string_view,bms::SystemSound> names[]{
        {"SELECT",bms::SystemSound::Select},{"DECIDE",bms::SystemSound::Decide},{"SCRATCH",bms::SystemSound::Scratch},
        {"FOLDER_OPEN",bms::SystemSound::FolderOpen},{"FOLDER_CLOSE",bms::SystemSound::FolderClose},
        {"OPTION_CHANGE",bms::SystemSound::OptionChange},{"PANEL_OPEN",bms::SystemSound::OptionOpen},
        {"PANEL_CLOSE",bms::SystemSound::OptionClose},{"STOP",bms::SystemSound::PlayStop},
        {"CLEAR",bms::SystemSound::ResultClear},{"FAIL",bms::SystemSound::ResultFail},
        {"COURSECLEAR",bms::SystemSound::CourseClear},{"COURSEFAIL",bms::SystemSound::CourseFail},
        {"DIFFICULTY",bms::SystemSound::DifficultyChange}};
    const auto& document=*result.document;
    for(const auto& command:document.commands) {
        if(!command.enabled||command.fields.size()<2||command.fields[1].empty())continue;
        for(const auto& [name,sound]:names) {
            if(command.name!=name)continue;
            try {
                files[static_cast<std::size_t>(sound)]=
                    resolveWildcardAsset(document.root,command.source,command.fields[1],document.header.files);
            } catch(const std::exception&) {} // A missing file leaves the usual sound.
        }
    }
    return files;
}
}

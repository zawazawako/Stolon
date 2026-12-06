#pragma once

// Debug ビルドの VST3 の名前を Stolon_dbg にする。Release 版と並べてホストに入れても区別できる
// CMakeLists.txt が MSVC の /FI で Debug の VST3 と vst3_helper に強制インクルードする
// どのソースよりも先に読まれるので、JUCE がコマンドラインで定義したプラグイン名をここで上書きできる
// vst3_helper は moduleinfo.json を作るので、そちらの名前もそろう

#ifdef JucePlugin_Name
 #undef JucePlugin_Name
#endif

#ifdef JucePlugin_Desc
 #undef JucePlugin_Desc
#endif

#define JucePlugin_Name "Stolon_dbg"
#define JucePlugin_Desc "Stolon_dbg"

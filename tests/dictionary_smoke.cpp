#include "MozcSystemLexicon.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <codecvt>
#include <locale>
#include <filesystem>
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::filesystem::path root(argv[1]);
    MozcSystemLexicon core(root / "mozc");
    assert(core.IsLoaded());
    auto check = [](MozcSystemLexicon& lex, const wchar_t* reading, const wchar_t* surface) {
        std::vector<LexiconEntry> entries;
        lex.LookupExact(reading, &entries);
        if (!std::any_of(entries.begin(), entries.end(), [&](const auto& e){return e.surface == surface;})) {
            std::cerr << "missing expected candidate; entries=" << entries.size() << '\n';
            std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv; std::cerr << cv.to_bytes(reading) << " expected " << cv.to_bytes(surface) << "\n"; for (auto& e:entries) std::cerr << cv.to_bytes(e.surface) << "\n";
            std::exit(1);
        }
    };
    check(core,L"にほん",L"日本");
    check(core,L"とうきょう",L"東京");
    check(core,L"かんじ",L"漢字");
    check(core,L"へんかん",L"変換");
    check(core,L"きょう",L"今日");
    std::vector<LexiconEntry> predictions;
    core.LookupPrediction(L"とうきょ", &predictions);
    assert(std::any_of(predictions.begin(), predictions.end(), [](const auto& e){return e.reading == L"とうきょう" && e.surface == L"東京";}));
    size_t checked = 0;
    { MozcSystemLexicon category(root / "android-categories" / "character"); assert(category.IsLoaded()); check(category, L"ああいいちろう", L"亜愛一郎"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "mythological_figure"); assert(category.IsLoaded()); check(category, L"あいえーてーす", L"アイエーテース"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "place"); assert(category.IsLoaded()); check(category, L"あいあいみさき", L"愛逢岬"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "address"); assert(category.IsLoaded()); check(category, L"あいおいしあさひ", L"相生市旭"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "station"); assert(category.IsLoaded()); check(category, L"あいかわえき", L"合川駅"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/religious/shrine"); assert(category.IsLoaded()); check(category, L"あえくにじんじゃ", L"敢国神社"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/religious/temple"); assert(category.IsLoaded()); check(category, L"あいぜんいん", L"愛染院"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/religious/church"); assert(category.IsLoaded()); check(category, L"あさくさもすく", L"浅草モスク"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/religious/monastery"); assert(category.IsLoaded()); check(category, L"さいほうにいん", L"西方尼院"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/education/school"); assert(category.IsLoaded()); check(category, L"あいのうがくえん", L"愛農学園"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/education/preschool"); assert(category.IsLoaded()); check(category, L"あさひようちえん", L"あさひ幼稚園"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/education/university"); assert(category.IsLoaded()); check(category, L"おおさかたわー", L"大阪タワー"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/education/research"); assert(category.IsLoaded()); check(category, L"いなあさひざ", L"伊那旭座"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/healthcare/hospital"); assert(category.IsLoaded()); check(category, L"あきたびょういん", L"あきた病院"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/healthcare/clinic"); assert(category.IsLoaded()); check(category, L"えがわてい", L"江川亭"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/healthcare/care"); assert(category.IsLoaded()); check(category, L"いけだけぼしょ", L"池田家墓所"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/public/government"); assert(category.IsLoaded()); check(category, L"あだちくやくしょ", L"足立区役所"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/public/police_fire"); assert(category.IsLoaded()); check(category, L"あそけいさつしょ", L"阿蘇警察署"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/public/judicial"); assert(category.IsLoaded()); check(category, L"あきたけいむしょ", L"秋田刑務所"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/public/postal"); assert(category.IsLoaded()); check(category, L"くっくらひるがの", L"クックラひるがの"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/cultural/museum"); assert(category.IsLoaded()); check(category, L"あずまずし", L"あずまずし"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/cultural/art_museum"); assert(category.IsLoaded()); check(category, L"うーびじゅつかん", L"Ў美術館"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/cultural/library"); assert(category.IsLoaded()); check(category, L"あけのとしょかん", L"明野図書館"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/cultural/memorial"); assert(category.IsLoaded()); check(category, L"あいすのやかた", L"愛洲の館"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/entertainment/theater"); assert(category.IsLoaded()); check(category, L"あいおいざ", L"相生座"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/entertainment/cinema"); assert(category.IsLoaded()); check(category, L"あいしてぃしねま", L"アイシティシネマ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/entertainment/live_venue"); assert(category.IsLoaded()); check(category, L"かめいどてんじん", L"亀戸天神"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/entertainment/amusement"); assert(category.IsLoaded()); check(category, L"あすけじんや", L"足助陣屋"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/sports/stadium"); assert(category.IsLoaded()); check(category, L"あさぎりありーな", L"朝霧アリーナ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/sports/gymnasium"); assert(category.IsLoaded()); check(category, L"いのきどうじょう", L"猪木道場"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/sports/golf"); assert(category.IsLoaded()); check(category, L"あじふぃにし", L"味フィ西"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/sports/ski"); assert(category.IsLoaded()); check(category, L"すたーしてぃ", L"スターシティ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/sports/aquatic"); assert(category.IsLoaded()); check(category, L"あるかさーる", L"アルカサール"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/commercial/shopping"); assert(category.IsLoaded()); check(category, L"あくうぇるもーる", L"アクウェルモール"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/commercial/restaurant"); assert(category.IsLoaded()); check(category, L"あいてむえひめ", L"アイテムえひめ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/commercial/market"); assert(category.IsLoaded()); check(category, L"あだちしじょう", L"足立市場"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/hospitality/hotel"); assert(category.IsLoaded()); check(category, L"あおいほてる", L"葵ホテル"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/hospitality/inn"); assert(category.IsLoaded()); check(category, L"あさまさんそう", L"あさま山荘"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/hospitality/hot_spring"); assert(category.IsLoaded()); check(category, L"あいおおんせん", L"秋穂温泉"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/transport/airport"); assert(category.IsLoaded()); check(category, L"あぐにくうこう", L"粟国空港"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/transport/harbor"); assert(category.IsLoaded()); check(category, L"あいおいこう", L"相生港"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/transport/railway_facility"); assert(category.IsLoaded()); check(category, L"あいちきかんく", L"愛知機関区"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/transport/road_facility"); assert(category.IsLoaded()); check(category, L"あいなでいりぐち", L"藍那出入口"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/transport/parking"); assert(category.IsLoaded()); check(category, L"かぜのまち", L"風の街"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/infrastructure/bridge"); assert(category.IsLoaded()); check(category, L"あいかわばし", L"相川橋"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/infrastructure/tunnel"); assert(category.IsLoaded()); check(category, L"あいもととんねる", L"愛本トンネル"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/infrastructure/dam"); assert(category.IsLoaded()); check(category, L"いわぐまいぜき", L"岩熊井堰"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/infrastructure/water_control"); assert(category.IsLoaded()); check(category, L"あさしおすいもん", L"朝潮水門"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/industrial/factory"); assert(category.IsLoaded()); check(category, L"あきうこうざん", L"秋保鉱山"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/industrial/power"); assert(category.IsLoaded()); check(category, L"あいえすえす", L"ISS"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/industrial/logistics"); assert(category.IsLoaded()); check(category, L"あきたかもつえき", L"秋田貨物駅"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/industrial/communications"); assert(category.IsLoaded()); check(category, L"あすてぃとくしま", L"アスティとくしま"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/recreation/park_garden"); assert(category.IsLoaded()); check(category, L"あいあいらんど", L"あいあいらんど"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/recreation/zoo_aquarium"); assert(category.IsLoaded()); check(category, L"かいげんいん", L"開元院"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/recreation/outdoor_nature"); assert(category.IsLoaded()); check(category, L"あさひしぜんかん", L"Asahi自然観"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/heritage/castle"); assert(category.IsLoaded()); check(category, L"あいづむら", L"会津村"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/heritage/archaeological_site"); assert(category.IsLoaded()); check(category, L"ああいせっくつ", L"アアイ石窟"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/heritage/historic_residence"); assert(category.IsLoaded()); check(category, L"あいづぶけやしき", L"会津武家屋敷"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/residential/housing_complex"); assert(category.IsLoaded()); check(category, L"あけのだんち", L"明野団地"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/residential/condominium"); assert(category.IsLoaded()); check(category, L"あいないだて", L"相内館"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/residential/mixed_use_building"); assert(category.IsLoaded()); check(category, L"いしのくら", L"石の蔵"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/military/base"); assert(category.IsLoaded()); check(category, L"あさみやごてん", L"朝宮御殿"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/military/garrison"); assert(category.IsLoaded()); check(category, L"ありまますいけ", L"有馬ます池"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "facility/military/training_ground"); assert(category.IsLoaded()); check(category, L"みらいーら", L"みらいーら"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "transport_route"); assert(category.IsLoaded()); check(category, L"ああせん", L"阿阿線"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "organization"); assert(category.IsLoaded()); check(category, L"あいあいえふ", L"IIF"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "lineage"); assert(category.IsLoaded()); check(category, L"あいあこすちょう", L"アイアコス朝"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "product"); assert(category.IsLoaded()); check(category, L"あいあいえす", L"IIS"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "vehicle"); assert(category.IsLoaded()); check(category, L"あいおわきゅう", L"アイオワ級"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "event/occasion/organized_event"); assert(category.IsLoaded()); check(category, L"あいしーゆーさい", L"ICU祭"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "event/occasion/observance"); assert(category.IsLoaded()); check(category, L"あいさいのひ", L"愛妻の日"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "event/occasion/exam_qualification"); assert(category.IsLoaded()); check(category, L"あいおーあい", L"IOI"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "event/incident/natural_disaster"); assert(category.IsLoaded()); check(category, L"あいおんたいふう", L"アイオン台風"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "event/incident/social_issue_litigation"); assert(category.IsLoaded()); check(category, L"あいづそうどう", L"会津騒動"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "event/history/conflict"); assert(category.IsLoaded()); check(category, L"あいざわじけん", L"相沢事件"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "award"); assert(category.IsLoaded()); check(category, L"あいあんくろす", L"アイアンクロス"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "agreement"); assert(category.IsLoaded()); check(category, L"あるてみすごうい", L"アルテミス合意"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "initiative"); assert(category.IsLoaded()); check(category, L"あかりのもりびと", L"燈の守り人"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/general/products_daily_goods"); assert(category.IsLoaded()); check(category, L"あいおいのまつ", L"相生の松"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/general/food_drink_cooking"); assert(category.IsLoaded()); check(category, L"あいがな", L"鮎河菜"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/general/internet_slang_culture"); assert(category.IsLoaded()); check(category, L"あいしーせつぞく", L"IC接続"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/general/neologisms_trends_youth_language"); assert(category.IsLoaded()); check(category, L"あいこら", L"アイコラ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/general/other_general"); assert(category.IsLoaded()); check(category, L"ああしまーる", L"アアシマール"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/information_communications"); assert(category.IsLoaded()); check(category, L"あいあいえす", L"IIS"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/mathematics_physics"); assert(category.IsLoaded()); check(category, L"あいこさすろん", L"アイコサスロン"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/chemistry_life_sciences"); assert(category.IsLoaded()); check(category, L"あいあーしぇっけ", L"アイアーシェッケ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/engineering_technology"); assert(category.IsLoaded()); check(category, L"あいあんかーてん", L"アイアンカーテン"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/earth_environment_resources"); assert(category.IsLoaded()); check(category, L"あいくちにつば", L"匕首に鍔"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/economics_management"); assert(category.IsLoaded()); check(category, L"あいおーぴーえす", L"IOPS"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/law_politics"); assert(category.IsLoaded()); check(category, L"あいゆうせいど", L"隘勇制度"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/humanities_social_sciences"); assert(category.IsLoaded()); check(category, L"あいえむでぃー", L"IMD"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/culture_arts_sports"); assert(category.IsLoaded()); check(category, L"あいおりすじん", L"アイオリス人"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "term/specialist/transport_safety_defense"); assert(category.IsLoaded()); check(category, L"あいすよっと", L"アイスヨット"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_franchise"); assert(category.IsLoaded()); check(category, L"あいどるぶしょう", L"IDOL舞SHOW"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_manga"); assert(category.IsLoaded()); check(category, L"ああいちろう", L"ああ一郎"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_anime"); assert(category.IsLoaded()); check(category, L"ああはりまなだ", L"ああ播磨灘"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "media_demographic/audience/shonen"); assert(category.IsLoaded()); check(category, L"ああいちろう", L"ああ一郎"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "media_demographic/audience/seinen"); assert(category.IsLoaded()); check(category, L"ああいいちろう", L"亜愛一郎"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "media_demographic/audience/shojo"); assert(category.IsLoaded()); check(category, L"あいからはじまる", L"アイからはじまる"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "media_demographic/audience/josei"); assert(category.IsLoaded()); check(category, L"あいすふぉれすと", L"アイスフォレスト"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "media_demographic/audience/kids"); assert(category.IsLoaded()); check(category, L"あいぜんまこと", L"愛染マコト"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "media_demographic/audience/unspecified"); assert(category.IsLoaded()); check(category, L"あいおいあおい", L"相生あおい"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_film"); assert(category.IsLoaded()); check(category, L"ああかいぐん", L"あゝ海軍"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_program"); assert(category.IsLoaded()); check(category, L"ああかあさん", L"ああ母さん"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_book"); assert(category.IsLoaded()); check(category, L"ああのむぎとうげ", L"あゝ野麦峠"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_game"); assert(category.IsLoaded()); check(category, L"あいおん", L"AION"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_music"); assert(category.IsLoaded()); check(category, L"ぁまのじゃく", L"ぁまのじゃく"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_stage"); assert(category.IsLoaded()); check(category, L"あいおいじし", L"相生獅子"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_periodical"); assert(category.IsLoaded()); check(category, L"あいぎにっぽう", L"愛岐日報"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "work_other"); assert(category.IsLoaded()); check(category, L"ああまきのしらべ", L"あゝ真希の調べ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "kampo"); assert(category.IsLoaded()); check(category, L"あせんやく", L"阿仙薬"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "medical"); assert(category.IsLoaded()); check(category, L"あいあいぴー", L"ＩＩＰ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/surname_origin_unconfirmed"); assert(category.IsLoaded()); check(category, L"あいえだ", L"相枝"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/given_name_origin_unconfirmed"); assert(category.IsLoaded()); check(category, L"おおきゆりね", L"おおきゆりね"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/personal_name_origin_unconfirmed"); assert(category.IsLoaded()); check(category, L"ああろん", L"アアロン"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/actor"); assert(category.IsLoaded()); check(category, L"あいうちなぎ", L"相内凪"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/voice_actor"); assert(category.IsLoaded()); check(category, L"あいかわありさ", L"相川亜利砂"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/musician"); assert(category.IsLoaded()); check(category, L"あいうちりな", L"愛内里菜"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/idol"); assert(category.IsLoaded()); check(category, L"あいかわなつ", L"相川なつ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/comedian"); assert(category.IsLoaded()); check(category, L"あいたはやと", L"会田勇人"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/broadcaster"); assert(category.IsLoaded()); check(category, L"あいうちゆうか", L"相内優香"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/online_creator"); assert(category.IsLoaded()); check(category, L"ぁぃぁぃ", L"ぁぃぁぃ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/sports"); assert(category.IsLoaded()); check(category, L"あいかわしょう", L"相川将"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/competitive_games"); assert(category.IsLoaded()); check(category, L"あいかわはるか", L"相川春香"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/writer"); assert(category.IsLoaded()); check(category, L"あいかわあきら", L"愛川晶"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/manga_illustration"); assert(category.IsLoaded()); check(category, L"あいおいやよい", L"あいおいやよい"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/film_game_creator"); assert(category.IsLoaded()); check(category, L"あまのだいち", L"天野大地"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/art_design"); assert(category.IsLoaded()); check(category, L"あおいうに", L"あおいうに"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/performing_arts"); assert(category.IsLoaded()); check(category, L"いけだみか", L"池田美佳"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/science_education"); assert(category.IsLoaded()); check(category, L"あいいそまこと", L"相磯慥"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/politics_public"); assert(category.IsLoaded()); check(category, L"あいかわとうべい", L"相川藤兵衛"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/business"); assert(category.IsLoaded()); check(category, L"あかぼしやのすけ", L"赤星弥之助"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/royalty_nobility"); assert(category.IsLoaded()); check(category, L"あいこさま", L"愛子さま"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/other_identified"); assert(category.IsLoaded()); check(category, L"あいうぇいうぇい", L"艾未未"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/thought"); assert(category.IsLoaded()); check(category, L"あうぐすてぃぬす", L"アウグスティヌス"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/surname_origin_japanese"); assert(category.IsLoaded()); check(category, L"ああふめす", L"アアフメス"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/surname_origin_foreign"); assert(category.IsLoaded()); check(category, L"あいとまーとふ", L"アイトマートフ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/given_name_origin_japanese"); assert(category.IsLoaded()); check(category, L"おおばやしまさみ", L"大林雅美"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/given_name_origin_foreign"); assert(category.IsLoaded()); check(category, L"あぬーしゅか", L"アヌーシュカ"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/personal_name_origin_japanese"); assert(category.IsLoaded()); check(category, L"あいうちかほ", L"相内香穂"); ++checked; }
    { MozcSystemLexicon category(root / "android-categories" / "person/personal_name_origin_foreign"); assert(category.IsLoaded()); check(category, L"あうれりあぬす", L"アウレリアヌス"); ++checked; }
    std::cout << "5 core lookups, 1 prediction, " << checked << " category samples passed\n";
}

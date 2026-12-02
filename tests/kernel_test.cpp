#include "../core/taggrammar_core.h"
#include "../ml/taggrammar_ml.h"
#include <algorithm>
#include <cstdio>
#include <chrono>
#include <random>
#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

static void core_tests() {
    tg_piece pieces[32]; size_t n = 0, d = 0; int match = 0; char out[64];
    assert(tg_tokenize("FIC-101.PV", 10, pieces, 32, &n) == TG_OK && n == 5);
    assert(pieces[0].kind == TG_LETTERS && pieces[0].length == 3);
    assert(tg_tokenize("", 0, pieces, 32, &n) == TG_INVALID);
    assert(tg_tokenize("A-1", 3, nullptr, 0, &n) == TG_NO_SPACE && n == 3);
    const std::string turkish = u8"İışğ-12";
    assert(tg_tokenize(turkish.data(), turkish.size(), pieces, 32, &n) == TG_OK && n == 3);
    assert(tg_check_shape(turkish.data(), turkish.size(), "ABCD-12", 7, &match) == TG_OK && match);
    assert(tg_check_shape("A-12", 4, "AB-12", 5, &match) == TG_OK && !match);
    assert(tg_skeleton("OIlSBZ-012", 10, out, sizeof out, &n) == TG_OK);
    assert(std::string(out) == "011582-012");
    assert(tg_skeleton(turkish.data(), turkish.size(), out, sizeof out, &n) == TG_OK && std::string(out) == turkish);
    assert(tg_skeleton("abc", 3, out, 3, &n) == TG_NO_SPACE && n == 3);
    std::vector<size_t> ws(64);
    assert(tg_distance("AB", 2, "BA", 2, 1, ws.data(), ws.size(), &d) == TG_OK && d == 1);
    assert(tg_distance(u8"İş", std::strlen(u8"İş"), u8"şİ", std::strlen(u8"şİ"), 1, ws.data(), ws.size(), &d) == TG_OK && d == 1);
    assert(tg_distance("abc", 3, "xyz", 3, 1, ws.data(), ws.size(), &d) == TG_OK && d == 2);
    const std::string bad = std::string("A") + char(0xff);
    assert(tg_tokenize(bad.data(), bad.size(), pieces, 32, &n) == TG_INVALID);
    assert(tg_check_shape(bad.data(), bad.size(), "1", 1, &match) == TG_INVALID);
    assert(tg_skeleton(bad.data(), bad.size(), out, sizeof out, &n) == TG_INVALID);
    assert(tg_distance(bad.data(), bad.size(), "X", 1, 1, ws.data(), ws.size(), &d) == TG_INVALID);
    assert(tg_distance(bad.data(), bad.size(), "X", 1, 1, ws.data(), 0, &d) == TG_INVALID);
    assert(tg_distance("X", 1, bad.data(), bad.size(), 1, ws.data(), 0, &d) == TG_INVALID);
    std::string long_name(1000, 'A'); std::vector<tg_piece> many(1000); std::vector<size_t> big(3003);
    assert(tg_tokenize(long_name.data(), long_name.size(), many.data(), many.size(), &n) == TG_OK && n == 1);
    assert(tg_check_shape(long_name.data(), long_name.size(), long_name.data(), long_name.size(), &match) == TG_OK && match);
    std::vector<char> large_out(1001);
    assert(tg_skeleton(long_name.data(), long_name.size(), large_out.data(), large_out.size(), &n) == TG_OK);
    assert(tg_distance(long_name.data(), long_name.size(), long_name.data(), long_name.size(), 0, big.data(), big.size(), &d) == TG_OK && d == 0);
}
static void learning_tests() {
    struct Row { std::string name, expected; bool planted; bool counterpart = false; };
    std::vector<Row> rows;
    for (int i=0;i<1175;++i) {
        char buf[32]; std::snprintf(buf,sizeof buf,"%s-%04d.PV", i%3==0 ? "FIC" : (i%3==1 ? "PIC" : "LIC"), i);
        rows.push_back({buf,"",false});
    }
    for (int i=0;i<25;++i) {
        const std::string original=rows[static_cast<size_t>(i)].name; std::string slip=original;
        if (i<8 || (i>=13 && i<20)) slip[4]='O';
        else if (i<13) slip.erase(3,1);
        else slip += ' ';
        if (i < 13) rows.push_back({slip,original,true,true});
        else { rows[static_cast<size_t>(i)]={slip,original,true,false}; }
    }
    for (int i=1175;i<1187;++i) { char buf[32]; std::snprintf(buf,sizeof buf,"%s-%04d.PV", i%3==0 ? "FIC" : (i%3==1 ? "PIC" : "LIC"), i); rows.push_back({buf,"",false,false}); }
    std::mt19937 rng(617); std::shuffle(rows.begin(),rows.end(),rng);
    std::vector<tg_text> names; for (const auto &r:rows) names.push_back({r.name.data(),r.name.size()});
    std::vector<tg_result> results(rows.size()); std::vector<char> buffer(100000); size_t required=0;
    assert(tg_learn_score(nullptr,0,results.data(),results.size(),buffer.data(),buffer.size(),&required)==TG_INVALID);
    assert(tg_learn_score(names.data(),names.size(),results.data(),results.size(),buffer.data(),buffer.size(),&required)==TG_OK);
    std::vector<size_t> by_surprise;
    for (size_t i=0;i<results.size();++i) if(results[i].kind==TG_NONE || results[i].kind==TG_UNUSUAL) by_surprise.push_back(i);
    std::stable_sort(by_surprise.begin(),by_surprise.end(),[&](size_t a,size_t b){return results[a].surprise>results[b].surprise;});
    for(size_t i=0;i<by_surprise.size();++i) {
        assert(results[by_surprise[i]].surprise_rank==i+1);
        if (i && results[by_surprise[i]].kind==TG_UNUSUAL) assert(results[by_surprise[i-1]].kind==TG_UNUSUAL);
    }
    std::vector<size_t> ranked; for(size_t i=0;i<rows.size();++i) if(results[i].kind!=TG_NONE) ranked.push_back(i);
    std::stable_sort(ranked.begin(),ranked.end(),[&](size_t a,size_t b){return results[a].confidence>results[b].confidence;});
    size_t found[2]={},correct[2]={}, false_alarm=0;
    for(size_t k=0;k<std::min(size_t(40),ranked.size());++k) { size_t i=ranked[k];
        if(rows[i].planted) { size_t group=rows[i].counterpart ? 0 : 1; ++found[group]; std::string fix(buffer.data()+results[i].correction_offset,results[i].correction_length); if(fix==rows[i].expected) ++correct[group]; } else ++false_alarm;
    }
    std::cout << "with counterpart: " << found[0] << "/13 found, " << correct[0] << "/13 corrected\nwithout counterpart: " << found[1] << "/12 found, " << correct[1] << "/12 corrected\nfalse alarms: " << false_alarm << "/1175\n";
    std::cout << std::flush;
    assert(found[0]+found[1]>=22 && correct[0]+correct[1]>=22 && false_alarm<=2);
}
static void independent_kinds_test() {
    const char *labels[] = {"missing separator", "doubled separator", "transposed letters", "wrong case"};
    std::vector<std::string> names;
    for (int i=0;i<1200;++i) { char text[32]; std::snprintf(text,sizeof text,"FIC-%04d.PV",i); names.emplace_back(text); }
    const std::string expected[] = {names[0], names[1], names[2], names[3]};
    names[0].erase(3,1); names[1].insert(3,"-"); std::swap(names[2][0],names[2][1]); names[3][0]='f';
    std::vector<tg_text> input; for (const auto &name:names) input.push_back({name.data(),name.size()});
    std::vector<tg_result> result(names.size()); std::vector<char> corrections(50000); size_t required=0;
    assert(tg_learn_score(input.data(),input.size(),result.data(),result.size(),corrections.data(),corrections.size(),&required)==TG_OK);
    for (size_t i=0;i<4;++i) {
        bool found=result[i].kind!=TG_NONE;
        std::string fix(corrections.data()+result[i].correction_offset,result[i].correction_length);
        bool right=fix==expected[i];
        std::cout << labels[i] << ": " << found << "/1 found, " << right << "/1 corrected";
        if (found && fix.empty()) {
            const std::string &example=names[result[i].family_example_index]; int same=0;
            assert(tg_check_shape(example.data(),example.size(),expected[i].data(),expected[i].size(),&same)==TG_OK && same);
            std::cout << "; does not fit its family (example: " << example << ")";
        }
        std::cout << " [correction: " << fix << "]" << std::endl;
        assert(found);
        if (i<2) assert(fix.empty()); else assert(right);
    }
}
static void hostile_tests() {
    size_t required=0; tg_result r[3]{}; char out[128];
    tg_text one{"A-1",3};
    assert(tg_learn_score(&one,1,r,3,out,sizeof out,&required)==TG_OK);
    tg_text same[3]={one,one,one};
    assert(tg_learn_score(same,3,r,3,out,sizeof out,&required)==TG_OK);
    tg_text series[]={{"FIC-001.PV",10},{"FIC-003.PV",10},{"PIC-001.PV",10}};
    tg_family families[3]; tg_gap gaps[3]; size_t nf=0,ng=0;
    assert(tg_summarize(series,3,families,3,&nf,gaps,3,&ng)==TG_OK);
    assert(nf==1 && families[0].count==3 && ng==1 && gaps[0].first==2 && gaps[0].last==2);
    assert(tg_summarize(series,3,nullptr,0,&nf,nullptr,0,&ng)==TG_NO_SPACE && nf==1 && ng==1);
    const std::string hidden=std::string("A")+u8"​"+"-1"; tg_text h{hidden.data(),hidden.size()};
    assert(tg_learn_score(&h,1,r,3,out,sizeof out,&required)==TG_OK && r[0].kind==TG_WHITESPACE && std::string(out,r[0].correction_length)=="A-1");
    for (const char *invisible : {u8" ", u8"⁠", u8" ", u8"؜", "\x01"}) {
        std::string text = std::string("A") + invisible + "-1"; tg_text item{text.data(), text.size()};
        assert(tg_learn_score(&item,1,r,3,out,sizeof out,&required)==TG_OK);
        assert(r[0].kind==TG_WHITESPACE && std::string(out,r[0].correction_length)=="A-1");
    }
    tg_text empty{"",0}; assert(tg_learn_score(&empty,1,r,3,out,sizeof out,&required)==TG_INVALID);
    const std::string bad(1,static_cast<char>(0xff)); tg_text invalid{bad.data(),bad.size()}; assert(tg_learn_score(&invalid,1,r,3,out,sizeof out,&required)==TG_INVALID);
    const std::string unicode=u8"İışğ-123"; tg_text u{unicode.data(),unicode.size()}; assert(tg_learn_score(&u,1,r,3,out,sizeof out,&required)==TG_OK);
    const std::string big(1000,'A'); tg_text b{big.data(),big.size()}; assert(tg_learn_score(&b,1,r,3,out,sizeof out,&required)==TG_OK);
    std::vector<std::string> storage; storage.reserve(100000); for(int i=0;i<100000;++i) { char text[32]; std::snprintf(text,sizeof text,"FIC-%06d.PV",i); storage.emplace_back(text); }
    std::vector<tg_text> input; input.reserve(storage.size()); for(const auto &s:storage) input.push_back({s.data(),s.size()});
    std::vector<tg_result> results(input.size()); std::vector<char> fixes(2000000);
    auto start=std::chrono::steady_clock::now(); int status=tg_learn_score(input.data(),input.size(),results.data(),results.size(),fixes.data(),fixes.size(),&required);
    double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    assert(status==TG_OK); std::cout << "100000 names: " << seconds << " seconds\n";
}
static void matching_tests() {
    std::vector<std::string> olds, news;
    for(int i=0;i<285;++i) { char a[48],b[48]; const char *unit=i%3==0 ? "FIC" : (i%3==1 ? "PIC" : "LIC"); std::snprintf(a,sizeof a,"%s-%03d.PV",unit,i); std::snprintf(b,sizeof b,"%s_%04d_PV",unit,i); olds.emplace_back(a); news.emplace_back(b); }
    for(int i=0;i<15;++i) { char a[64]; std::snprintf(a,sizeof a,"ORPHANUNRELATEDLONGNAME%c%c%c",'A'+i/26,'A'+i%26,'Q'); olds.emplace_back(a); }
    for(int i=0;i<20;++i) { char b[64]; std::snprintf(b,sizeof b,"ZZZZZZZZZZZZZZZZZZZZZZZZ%03d",i); news.emplace_back(b); }
    for(int i=0;i<5;++i) news.push_back(news[static_cast<size_t>(i)]+"X");
    std::vector<tg_text> a,b; for(auto &x:olds) a.push_back({x.data(),x.size()}); for(auto &x:news) b.push_back({x.data(),x.size()});
    std::vector<tg_match_result> result(a.size());
    assert(tg_match(a.data(),a.size(),b.data(),b.size(),result.data(),result.size())==TG_OK);
    size_t right=0,wrong_unflagged=0,unmatched=0; std::vector<bool> used(b.size());
    for(size_t i=0;i<result.size();++i) { auto r=result[i]; assert(r.confidence>=0 && r.confidence<=1);
        if(r.partner<0) { if(i>=285) ++unmatched; continue; }
        size_t j=static_cast<size_t>(r.partner); assert(j<b.size() && !used[j]); used[j]=true;
        if(i<285 && j==i) ++right; else if(!r.needs_human) ++wrong_unflagged;
    }
    size_t new_unmatched=0; for(size_t j=285;j<305;++j) if(!used[j]) ++new_unmatched;
    for(size_t i=0;i<285;++i) assert(!result[i].needs_human && result[i].confidence == 1.0);
    std::cout << "matching pairs right: " << right << "/285; wrong unflagged: " << wrong_unflagged << "; old unmatched: " << unmatched << "/15; new unmatched: " << new_unmatched << "/20 plus 5 ambiguous alternatives\n";
    std::cout << std::flush;
    assert(right==285 && wrong_unflagged==0 && unmatched==15 && new_unmatched==20);
}
static void hard_unmatched_test() {
    std::vector<std::string> olds, news;
    for (int i=0;i<285;++i) { char a[48],b[48]; std::snprintf(a,sizeof a,"FIC-%03d.PV",i); std::snprintf(b,sizeof b,"TIC_%04d_PV",i); olds.emplace_back(a); news.emplace_back(b); }
    for (int i=0;i<15;++i) { char a[64]; std::snprintf(a,sizeof a,"ORPHANUNRELATEDLONGNAME%03d",i); olds.emplace_back(a); }
    for (int i=0;i<20;++i) { char b[64]; std::snprintf(b,sizeof b,"ZZZZZZUNRELATEDNEWDEVICE%03d",i); news.emplace_back(b); }
    for (int i=0;i<5;++i) news.push_back(news[static_cast<size_t>(i)]+"X");
    std::vector<tg_text> a,b; for(const auto &x:olds) a.push_back({x.data(),x.size()}); for(const auto &x:news) b.push_back({x.data(),x.size()});
    std::vector<tg_match_result> result(a.size());
    assert(tg_match(a.data(),a.size(),b.data(),b.size(),result.data(),result.size())==TG_OK);
    size_t paired_flagged=0, wrong_unflagged=0;
    for(size_t i=0;i<result.size();++i) if(result[i].partner>=0) {
        bool wrong=i>=285 || static_cast<size_t>(result[i].partner)!=i;
        if(wrong && !result[i].needs_human) ++wrong_unflagged;
        if(i>=285 && result[i].needs_human) ++paired_flagged;
    }
    std::cout << "hard unmatched paired and flagged: " << paired_flagged << "/15; wrong unflagged: " << wrong_unflagged << '\n';
    assert(wrong_unflagged==0);
}
static void matching_exact_and_ambiguous_test() {
    tg_text old[] = {{"FIC-101.PV",10}, {"FIC-102.PV",10}};
    tg_text unique[] = {{"FIC-101.PV",10}, {"FIC-103.PV",10}};
    tg_match_result result[2];
    assert(tg_match(old,2,unique,2,result,2)==TG_OK);
    assert(result[0].partner==0 && result[0].confidence==1.0 && !result[0].needs_human);
    assert(result[1].partner==-1);
    tg_text duplicate[] = {{"FIC-101.PV",10}, {"FIC-101.PV",10}};
    assert(tg_match(old,1,duplicate,2,result,2)==TG_OK);
    assert(result[0].partner>=0 && result[0].needs_human);
    assert(tg_match(duplicate,2,old,1,result,2)==TG_OK);
    assert((result[0].partner<0 || result[0].needs_human) && (result[1].partner<0 || result[1].needs_human));
}
static void matching_digit_and_letter_regression_tests() {
    tg_text old[] = {{"FIC-400.PV",10}};
    tg_text different_number[] = {{"FIC_0500_PV",11}};
    tg_match_result result[1];
    assert(tg_match(old,1,different_number,1,result,1)==TG_OK);
    assert(result[0].partner==-1);
    tg_text different_letters[] = {{"FIC-400.SV",10}};
    assert(tg_match(old,1,different_letters,1,result,1)==TG_OK);
    assert(result[0].partner==0 && result[0].needs_human);
    assert(result[0].confidence>0.0 && result[0].confidence<1.0);
    tg_text unrelated_old[] = {{"ABC",3}};
    tg_text unrelated_new[] = {{"XYZ-DEF",7}};
    assert(tg_match(unrelated_old,1,unrelated_new,1,result,1)==TG_OK);
    assert(result[0].partner==-1);
}
int main() { core_tests(); std::cout << "core tests passed\n"; learning_tests(); independent_kinds_test(); hostile_tests(); matching_tests(); hard_unmatched_test(); matching_exact_and_ambiguous_test(); matching_digit_and_letter_regression_tests(); }

#include <gtest/gtest.h>
import trie;
import std;

TEST(TrieTest,InsertSmth){
    auto t = Trie{};
    t.insert("user","client0");
    EXPECT_EQ(t.empty(),false);
}


TEST(TrieTest,ExactMatch){
    auto t = Trie{};
    t.insert("user","client0");
    EXPECT_EQ(t.get("user"), std::vector<std::string>{"client0"});
}

TEST(TrieTest,UnMatch){
    auto t = Trie{};
    t.insert("auto","client0");
    EXPECT_EQ(t.get("user"), std::vector<std::string>{});   
}

TEST(TrieTest,Shorter_Key){
    auto t = Trie{};
    t.insert("user","client0");
    EXPECT_EQ(t.get("us"), std::vector<std::string>{});
}

TEST(TrieTest,NestedKeys){
    auto t = Trie{};
    t.insert("user","client0");
    t.insert("us","client1");
    t.insert("user.up","client2");
    auto result = std::vector<std::string>{"client1", "client0", "client2"};
    EXPECT_EQ(t.get("user.update"), result);
}

TEST(TrieTest,UniversalSub){
    auto t = Trie{};
    t.insert("","client0");
    t.insert("","client1");
    auto result = std::vector<std::string>{"client0", "client1"};
    EXPECT_EQ(t.get("user.update"), result);
    EXPECT_EQ(t.get("auto"), result);
    EXPECT_EQ(t.get("all"), result);
    
    
}

TEST(TrieTest,NestedKeyAndUniversalSub){
    auto t = Trie{};
    t.insert("user","client0");
    t.insert("us","client1");
    t.insert("user.up","client2");
    t.insert("","client3");
    auto result = std::vector<std::string>{"client3","client1", "client0", "client2"};
    EXPECT_EQ(t.get("user.update"), result);
}

TEST(TrieTest,EmptyTrie){
    auto t = Trie{};
    EXPECT_EQ(t.get("user"), std::vector<std::string>{});
}


TEST(TrieTest,AllMsg){
    auto t = Trie{};
    t.insert("","client0");
    auto result = std::vector<std::string>{"client0"};
    EXPECT_EQ(t.get("user.update"), result);
    EXPECT_EQ(t.get("auto"), result);
    EXPECT_EQ(t.get("u"), result);
    EXPECT_EQ(t.get("a"), result);
    EXPECT_EQ(t.get("user"), result);
}


TEST(TrieTest,RmOneClient){
    auto t = Trie{};
    t.insert("user","client0");
    t.insert("user","client1");
    t.remove("user","client1");
    auto result = std::vector<std::string>{"client0"};
    EXPECT_EQ(t.get("user"), result);
}

TEST(TrieTest,RmParentPrefix){
    auto t = Trie{};
    t.insert("user","client0");
    t.insert("user.update","client1");
    t.remove("user","client0");
    auto result = std::vector<std::string>{"client1"};
    EXPECT_EQ(t.get("user.update"), result);
}


TEST(TrieTest,RmAll){
    auto t = Trie{};
    t.insert("user","client0");
    t.insert("user.update","client1");
    EXPECT_FALSE(t.empty());
    t.remove("user","client0");
    t.remove("user.update","client1");
    EXPECT_TRUE(t.empty());
}

TEST(TrieTest,RmNoneExistPrefix){
    auto t = Trie{};
    auto result = std::vector<std::string>{"client0","client1"};
    t.insert("user","client0");
    t.insert("user.update","client1");
    t.remove("auto","client0");
    EXPECT_EQ(t.get("user.update"), result);
    t.remove("user.update","client2");
    EXPECT_EQ(t.get("user.update"), result);
    t.remove("user.x", "client0");
    EXPECT_EQ(t.get("user.update"), result);
    t.remove("us", "client0");
    EXPECT_EQ(t.get("user.update"), result);
    t.remove("user", "client9");
    EXPECT_EQ(t.get("user.update"), result);
}


auto all_prefix(const std::vector<std::pair<std::string,std::string>>& pair_vec,std::string_view key) -> std::vector<std::string>{
    auto res = std::vector<std::string>{};
    
    for (const auto& p : pair_vec ){
        if(key.starts_with(p.first)){
            res.push_back(p.second);
        }
    }
    return res;
}

TEST(TrieTest,BigRandomTest){
    std::mt19937 gen(42);
    auto rnd_str = [&gen](std::size_t min,std::size_t max){
        constexpr std::string_view alphabet =  "ab.";
        std::uniform_int_distribution<size_t> len_dist(min, max);
        std::uniform_int_distribution<size_t> char_dist(0, alphabet.size() - 1);
        
        size_t length = len_dist(gen);
        std::string result;
        result.reserve(length);
        for (std::size_t i = 0;i < length;++i){
            result.push_back(alphabet[char_dist(gen)]);
        }
        return result;
    };

    auto t = Trie{};
    auto test_vec = std::vector<std::pair<std::string, std::string>>{};

    //create new etalon vec and test trie
    for (int i = 1; i <= 1000; ++i) {
        auto rnd_s = rnd_str(0, 4);
        auto client = std::format("client{}", i);
        t.insert(rnd_s,client);
        test_vec.emplace_back(std::make_pair(rnd_s,client));
    }
     //test eq
    for (int i = 1; i<=2000;++i){
        auto rnd_s = rnd_str(0, 6);
        auto etalon = all_prefix(test_vec, rnd_s);
        auto my = t.get(rnd_s);
        std::sort(etalon.begin(),etalon.end());
        std::sort(my.begin(),my.end());
        ASSERT_EQ(etalon,my)  << "key=" << rnd_s;
    }
    //rm second half element
    for (int i = 1; i<=1000;++i){
        if (i % 2 == 0){
            auto tmp_pair = std::move(test_vec.back());
            test_vec.pop_back();
            t.remove(tmp_pair.first, tmp_pair.second);
            
        }
    }
    //test eq
    for (int i = 1; i<=2000;++i){
        auto rnd_s = rnd_str(0, 6);
        auto etalon = all_prefix(test_vec, rnd_s);
        auto my = t.get(rnd_s);
        std::sort(etalon.begin(),etalon.end());
        std::sort(my.begin(),my.end());
        ASSERT_EQ(etalon,my) << "key=" << rnd_s;
    }
    //rm all
    while(test_vec.size() != 0){
        auto tmp_pair = std::move(test_vec.back());
        test_vec.pop_back();
        t.remove(tmp_pair.first, tmp_pair.second);    
    }
    EXPECT_TRUE(t.empty());
}

TEST(TrieTest,RmNonExist){
    auto t = Trie{};
    EXPECT_FALSE(t.remove("123", "subscriber"));
    t.insert("user","client0");
    EXPECT_FALSE(t.remove("user", "client1"));
    EXPECT_TRUE(t.remove("user", "client0"));
    t.insert("user","client1");
    EXPECT_TRUE(t.remove("user","client1"));
}

TEST(TrieTest,DoubleInsert){
    auto t = Trie{};
    EXPECT_TRUE(t.insert("user","client0"));
    EXPECT_FALSE(t.insert("user","client0"));
    EXPECT_EQ(t.get("user").size(),1);
}
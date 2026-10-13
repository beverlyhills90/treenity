#include <gtest/gtest.h>
import std;
import channel;

TEST(ChannelTest, ReceiveWaitsForSend){
    int res = 0;
    auto shred_chan = std::make_shared<chan::Channel<int>>();
    {
        std::jthread worker([shred_chan,&res](){
            auto res_tmp = shred_chan->receive();
            if(res_tmp.has_value()){
                res = *res_tmp;
            }
        });
        auto res =shred_chan->send(42);
        EXPECT_TRUE(res);
    }
    EXPECT_EQ(res, 42);
}


TEST(ChannelTest, KeepsOrder){
    auto res = std::vector<int>{};
    auto shred_chan = std::make_shared<chan::Channel<int>>();
    {
        std::jthread worker([shred_chan,&res](){
            for(;;) {
                auto res_tmp = shred_chan->receive();
                if(res_tmp.has_value()){
                    res.push_back(*res_tmp);                    
                }
                else {
                    break;
                }
            }
        });
        auto sended = shred_chan->send(1);
        EXPECT_TRUE(sended);
        sended = shred_chan->send(2);
        EXPECT_TRUE(sended);
        sended = shred_chan->send(3);
        EXPECT_TRUE(sended);
        shred_chan->close();
    }
    auto expected = std::vector<int>{1, 2, 3};
    EXPECT_EQ(res,expected);
}


TEST(ChannelTest, SendToClosedChannelFails){
    int res = 0;
    auto shred_chan = std::make_shared<chan::Channel<int>>();
    {
        std::jthread worker([shred_chan,&res](){
            auto res_tmp = shred_chan->receive();
            if(res_tmp.has_value()){
                res = *res_tmp;
            }
        });
        shred_chan->close();
    }
    auto sended = shred_chan->send(42);
    EXPECT_FALSE(sended);
}



TEST(ChannelTest, DoubleCloseIsSafe){
    int res = 0;
    auto shred_chan = std::make_shared<chan::Channel<int>>();
    {
        std::jthread worker([shred_chan,&res](){
            auto res_tmp = shred_chan->receive();
            if(res_tmp.has_value()){
                res = *res_tmp;
            }
        });
        shred_chan->close();
        shred_chan->close();
    }
    auto sended = shred_chan->send(42);
    EXPECT_FALSE(sended);
}




TEST(ChannelTest, ClosedEmptyReturnsNullopt){
    auto res = std::vector<int>{};
    auto shred_chan = std::make_shared<chan::Channel<int>>();
    {
        std::jthread worker([shred_chan,&res](){
            for(;;) {
                auto res_tmp = shred_chan->receive();
                if(res_tmp.has_value()){
                    res.push_back(*res_tmp);                    
                }
                else {
                    break;
                }
            }
        });
        shred_chan->close();
    }
    EXPECT_EQ(res,std::vector<int>{});
}


TEST(ChannelTest, DrainsAfterClose){
    auto res = std::vector<int>{};
    auto shred_chan = std::make_shared<chan::Channel<int>>();
    {
        auto shred_chan = std::make_shared<chan::Channel<int>>();
        {
            std::jthread worker([shred_chan,&res](){
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                for(;;) {
                    auto res_tmp = shred_chan->receive();
                    if(res_tmp.has_value()){
                        res.push_back(*res_tmp);                    
                    }
                    else {
                        break;
                    }
                }
            });
            auto sended = shred_chan->send(1);
            EXPECT_TRUE(sended);
            sended = shred_chan->send(2);
            EXPECT_TRUE(sended);
            sended = shred_chan->send(3);
            EXPECT_TRUE(sended);
            shred_chan->close();
            EXPECT_TRUE(shred_chan->is_close());
        }
    }
    auto expected = std::vector<int>{1, 2, 3};
    EXPECT_EQ(res,expected);
}

TEST(ChannelTest, MoveOnlyType){
    std::unique_ptr<int> res_ptr;
    std::unique_ptr<int> send_ptr = std::make_unique<int>(87);
    
    auto shred_chan = std::make_shared<chan::Channel<std::unique_ptr<int>>>();

    {
        std::jthread worker([shred_chan,&res_ptr](){
            for(;;) {
                auto res_tmp = shred_chan->receive();
                if(res_tmp.has_value()){
                    res_ptr = std::move(*res_tmp);                  
                }
                else {
                    break;
                }
            }
        });
        auto sended = shred_chan->send(std::move(send_ptr));
        EXPECT_TRUE(sended);
        shred_chan->close();
        EXPECT_TRUE(shred_chan->is_close());
    
    }
    
    EXPECT_EQ(*res_ptr,87);
}

TEST(ChannelTest, MoveOnlyAcrossThreads){
    auto shred_chan = std::make_shared<chan::Channel<std::unique_ptr<int>>>();
    std::unique_ptr<int> res_ptr;
    {
    //consumer
        std::jthread worker([shred_chan,&res_ptr](){
            for(;;) {
                auto res_tmp = shred_chan->receive();
                if(res_tmp.has_value()){
                    res_ptr = std::move(*res_tmp);                  
                }
                else {
                    break;
                }
            }
        });
    //producer
        std::unique_ptr<int> send_ptr = std::make_unique<int>(87);
        {
            std::jthread worker([shred_chan,&send_ptr](){
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                auto sended = shred_chan->send(std::move(send_ptr));
                EXPECT_TRUE(sended);
                shred_chan->close();
                EXPECT_TRUE(shred_chan->is_close());
                
            });
        }
    }
    EXPECT_EQ(*res_ptr,87);
}

TEST(ChannelTest, CloseWakesBlockedReceiver){
    std::string result = "open";
    auto shred_chan = std::make_shared<chan::Channel<std::unique_ptr<int>>>();
    {
    //consumer
        std::jthread worker([shred_chan,&result](){
            auto res_tmp = shred_chan->receive();
            if(!res_tmp.has_value()){
                result = "close";
            }
        });
    //producer
        {
            std::jthread worker([shred_chan](){
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                shred_chan->close();
                EXPECT_TRUE(shred_chan->is_close());
                
            });
        }
    }
    EXPECT_EQ(result, "close");
}


TEST(ChannelTest, LoadKeepsAllInOrder){
    std::vector<std::size_t> result;
    std::vector<std::size_t> expected_vec;
    auto shred_chan = std::make_shared<chan::Channel<std::size_t>>();
    {
    //consumer
        std::jthread worker([shred_chan,&result](){
            for(;;){
                auto res_tmp = shred_chan->receive();
                if(res_tmp.has_value()){
                    result.push_back(*res_tmp);
                }
                else{
                    break;
                }
            }
        });
    //producers
    
        {
            for (std::size_t i = 0; i <= 100000;++i){
                auto sended = shred_chan->send(i);
                EXPECT_TRUE(sended);
                expected_vec.push_back(i);
            }
        }
        shred_chan->close();
        EXPECT_TRUE(shred_chan->is_close());
    }
    EXPECT_EQ(result,expected_vec);
}

/*
 Однопоточные:
//- [ ] отправил и получил
//- [ ] порядок 1, 2, 3
//- [ ] send в закрытый канал возвращает false
//- [ ] двойной close не падает
//- [ ] пустой и закрытый: receive сразу nullopt
//- [ ] что остаётся после close (по решению A)
//- [ ] unique_ptr (без копирования)

С потоками:
// - [ ] receive ждёт send
- [ ] close будит спящий receive
- [ ] нагрузка: 100 000 чисел, все и по порядку 
*/
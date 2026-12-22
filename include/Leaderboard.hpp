#pragma once

#include <string>
#include <vector>

// The online top ten. Requests run in the background, one at a time, and update() picks up the
// answer, so the game never waits for the network. The server is in leaderboard/worker.js.
class Leaderboard {
public:
    static constexpr size_t MIN_NAME = 2;
    static constexpr size_t MAX_NAME = 10;

    enum Status { LOADING, READY, OFFLINE, NAME_REFUSED };

    struct Place {
        int rank;
        int score;
        bool me;
        std::string name;
    };

    Leaderboard();

    void update();                             // call once per frame
    void refresh();                            // fetch the board, and send a score that is still waiting
    void submit(int score, float seconds);     // a finished run
    void setName(const std::string& newName);

    Status getStatus() const { return status; }
    const std::vector<Place>& getPlaces() const { return places; }
    int getRank() const { return rank; }       // 0 until the player has a score on the board
    const std::string& getName() const { return name; }

private:
    std::string id;            // secret random id that marks this player's row
    std::string name;
    std::string oldName;       // goes back to this if the server refuses the new one
    int waitingScore;          // best score the server hasn't confirmed yet
    float waitingSeconds;

    Status status;
    std::vector<Place> places;
    int rank;

    bool busy;                 // a request is on its way
    bool again;                // something changed since it left, so send another one after it
    int sentScore;

    void send();
    void handleReply(const std::string& reply);
    void save() const;
    void load();
};

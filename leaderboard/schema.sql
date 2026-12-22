CREATE TABLE IF NOT EXISTS players (
    player  TEXT    PRIMARY KEY,        -- salted hash of the player's id
    name    TEXT    NOT NULL,
    best    INTEGER NOT NULL CHECK (best > 0),
    reached INTEGER NOT NULL            -- when that best was set, in ms; the earlier one wins a tie
) STRICT;

CREATE INDEX IF NOT EXISTS players_by_best ON players (best DESC, reached ASC, player ASC);

-- requests per address (hashed) per minute, for the rate limit
CREATE TABLE IF NOT EXISTS requests (
    who    TEXT    NOT NULL,
    minute INTEGER NOT NULL,
    hits   INTEGER NOT NULL,
    PRIMARY KEY (who, minute)
) STRICT;

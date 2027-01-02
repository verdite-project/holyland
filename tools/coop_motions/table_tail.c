/* ---- Whose they are -------------------------------------------------------------------------------------- */

static const struct { int from, to; const CoopMotion *strike; } swords[] = {
    {1000, 1000, &punch},
    {1002, 1002, &thrust}, /* rapiers */
    {1004, 1004, &cut_back}, /* the Knight Sword */
    {1008, 1008, &thrust}, /* Tsunami */
    {1010, 1010, &backhand}, /* Triple Fang */
    {1013, 1013, &sweep}, /* the Bastard Sword */
    {1014, 1014, &straight}, /* Wavecrasher */
    {1015, 1015, &great}, /* the Great Sword */
    {1018, 1018, &slam}, /* the pickaxes */
    {1020, 1020, &cut_back}, /* Frostbite */
    {1024, 1026, &axe}, /* the two-handed axes and hammers */
    {1027, 1027, &backhand}, /* the Queen's Sword */
    {1032, 1036, &backhand}, /* daggers */
    {1037, 1038, &cut_level}, /* the Broad Sword, Venomblade */
    {1039, 1039, &sweep}, /* the Darkwarven sword */
    {1040, 1041, &straight}, /* Windslayer, whole and broken */
    {1042, 1042, &slam}, /* Earthquake */
};

CoopMotions CoopMotions_Of(int number, CoopHands hands) {
    size_t i;

    if (hands == COOP_HANDS_BOW) {
        return (CoopMotions){NULL, &bow_aim, &bow_loose};
    }
    if (hands == COOP_HANDS_CROSSBOW) {
        return (CoopMotions){NULL, &crossbow_aim, &crossbow_loose};
    }
    for (i = 0; i < sizeof(swords) / sizeof(swords[0]); i++) {
        if (number >= swords[i].from && number <= swords[i].to) {
            return (CoopMotions){swords[i].strike, NULL, NULL};
        }
    }
    return (CoopMotions){hands == COOP_HANDS_TWO ? &sweep : &cut, NULL, NULL};
}

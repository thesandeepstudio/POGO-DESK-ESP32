// Video ideas for "But Why, Rusty?": a new one every day. Finished videos are left out.
#pragma once

static const char* const kQuestions[] = {
  "Why do cats purr?", "Why do cats land on their feet?", "Why do dogs tilt their heads?",
  "Why do dogs wag their tails?", "Why are flamingos pink?", "Why do zebras have stripes?",
  "Why do fireflies glow?", "Why do moths circle lamps?", "Why do birds fly in a V?",
  "Why don't birds fall while asleep?", "Why do owls turn their heads so far?",
  "Why do geckos stick to walls?", "Why do crabs walk sideways?", "Why do bees dance?",
  "Why do woodpeckers peck wood?", "Why don't penguins freeze?", "Why do camels have humps?",
  "Why do giraffes have long necks?", "Why do cows chew all day?", "Why do leaves change color?",
  "Why do sunflowers face the sun?", "Why do roses have thorns?", "Why does cut grass smell?",
  "Why does rain have a smell?", "Why is the sky blue?", "Why is the sunset red?",
  "Why do stars twinkle?", "Why does the Moon change shape?", "Why do we see one side of the Moon?",
  "Why is Mars red?", "Why is Pluto not a planet?", "Why does Saturn have rings?",
  "Why do astronauts float?", "Why is snow white?", "Why does ice float?", "Why is the sea salty?",
  "Why does thunder come after lightning?", "Why don't clouds fall down?", "Why are rainbows curved?",
  "Why do we dream?", "Why do we laugh?", "Why do we blush?", "Why do we cry when we are sad?",
  "Why do we have eyebrows?", "Why do we have fingerprints?", "Why do we get wisdom teeth?",
  "Why do knuckles crack?", "Why do we shiver?", "Why do we snore?", "Why does hair turn grey?",
  "Why does spinning make us dizzy?", "Why do eyes look red in photos?", "Why does spicy food burn?",
  "Why does popcorn pop?", "Why does cheese have holes?", "Why does mint feel cold?",
  "Why do bananas turn brown?", "Why does soda fizz?", "Why does coffee wake you up?",
  "Why do magnets stick?", "Why do planes leave white lines?"
};
const int kQuestionCount = sizeof(kQuestions) / sizeof(kQuestions[0]);
static_assert(kQuestionCount % 17 != 0, "17 must reach every question");

static const char* questionToday() { return kQuestions[(dayNumber() * 17) % kQuestionCount]; }

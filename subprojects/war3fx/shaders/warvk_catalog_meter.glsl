// The night slope in log2(lux) is slope * lux / (lux + additionalLux).
// The compact smooth minimum blends slopes with positive weights summing to
// one. It is exactly the lower branch outside the authored interval.
float photographicEV(float lux, float day, float referenceEV, float slope,
                     float referenceLux, float additionalLux, float width) {
    float ratio = (max(lux, 0.000001f) + additionalLux) / (referenceLux + additionalLux);
    float night = referenceEV + slope * log2(ratio);
    float overlap = max(width - abs(night - day), 0.0f);
    return min(night, day) - overlap * overlap / (4.0f * max(width, 0.000001f));
}

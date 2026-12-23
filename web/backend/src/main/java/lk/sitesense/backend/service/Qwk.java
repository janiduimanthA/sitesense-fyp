package lk.sitesense.backend.service;

import java.util.List;

/**
 * Quadratic weighted kappa on the fixed grade scale 1-4, the same measure the Python pipeline reports
 * (sklearn cohen_kappa_score with labels 1-4 and quadratic weights). 1 = perfect agreement, 0 = chance.
 */
public final class Qwk {

    public static final int K = 4;

    private Qwk() {
    }

    /** Returns null when kappa is undefined (fewer than 2 pairs, or both raters gave one grade throughout). */
    public static Double of(List<int[]> pairs) {
        if (pairs.size() < 2) return null;
        double[][] observed = new double[K][K];
        double[] histA = new double[K];
        double[] histB = new double[K];
        for (int[] p : pairs) {
            int a = p[0] - 1, b = p[1] - 1;
            if (a < 0 || a >= K || b < 0 || b >= K) throw new IllegalArgumentException("grades must be 1-4");
            observed[a][b]++;
            histA[a]++;
            histB[b]++;
        }
        double n = pairs.size();
        double num = 0, den = 0;
        for (int i = 0; i < K; i++) {
            for (int j = 0; j < K; j++) {
                double w = (double) (i - j) * (i - j) / ((K - 1) * (K - 1));
                num += w * observed[i][j];
                den += w * histA[i] * histB[j] / n;
            }
        }
        return den == 0 ? null : 1 - num / den;
    }

    /** Confusion counts: rows = first rater (grade 1-4), columns = second. */
    public static int[][] confusion(List<int[]> pairs) {
        int[][] m = new int[K][K];
        for (int[] p : pairs) m[p[0] - 1][p[1] - 1]++;
        return m;
    }
}

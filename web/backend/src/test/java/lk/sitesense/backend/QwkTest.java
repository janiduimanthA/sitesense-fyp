package lk.sitesense.backend;

import lk.sitesense.backend.service.Qwk;
import org.junit.jupiter.api.Test;

import java.util.ArrayList;
import java.util.List;

import static org.junit.jupiter.api.Assertions.*;

/** Expected values come from sklearn cohen_kappa_score(labels=[1,2,3,4], weights="quadratic"), as the pipeline uses. */
class QwkTest {

    private static List<int[]> pairs(int[] a, int[] b) {
        List<int[]> out = new ArrayList<>();
        for (int i = 0; i < a.length; i++) out.add(new int[]{a[i], b[i]});
        return out;
    }

    @Test
    void matchesSklearn() {
        List<int[]> p = pairs(new int[]{1, 2, 3, 4, 4, 2, 1, 3, 2, 4}, new int[]{1, 2, 4, 4, 3, 1, 1, 3, 3, 4});
        assertEquals(0.8507462686567164, Qwk.of(p), 1e-12);
    }

    @Test
    void oppositeRatingsScoreMinusOne() {
        assertEquals(-1.0, Qwk.of(pairs(new int[]{1, 1, 2, 2}, new int[]{2, 2, 1, 1})), 1e-12);
    }

    @Test
    void perfectAgreementScoresOne() {
        assertEquals(1.0, Qwk.of(pairs(new int[]{1, 2, 3, 4}, new int[]{1, 2, 3, 4})), 1e-12);
    }

    @Test
    void undefinedCasesReturnNull() {
        assertNull(Qwk.of(pairs(new int[]{3}, new int[]{3})));
        assertNull(Qwk.of(pairs(new int[]{2, 2, 2}, new int[]{2, 2, 2})));
    }

    @Test
    void confusionCountsRowsAsFirstRater() {
        int[][] m = Qwk.confusion(pairs(new int[]{1, 1, 4}, new int[]{2, 2, 4}));
        assertEquals(2, m[0][1]);
        assertEquals(1, m[3][3]);
    }
}

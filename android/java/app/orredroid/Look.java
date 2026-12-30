package app.orredroid;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/** Android's own screens and pop-ups in the colours of the game's menus (host/quitmenu.c). */
final class Look {
    static final int TITLE = 0xfff2f6fc, TEXT = 0xffe2e9f3, HINT = 0xffa6b4ca;
    private static final int TOP = 0xff182130, BOTTOM = 0xff0c111a, BORDER = 0xff3e506c;
    private static final int BLUE = 0xff428eff, PLAIN = 0xff263246, PLAIN_EDGE = 0xff526686;

    private Look() { }

    static int dp(Context context, float size) {
        return Math.round(context.getResources().getDisplayMetrics().density * size);
    }

    static TextView text(Context context, String words, float size, int colour) {
        TextView text = new TextView(context);
        text.setText(words);
        text.setTextSize(size);
        text.setTextColor(colour);
        text.setLineSpacing(0, 1.15f);
        return text;
    }

    static TextView title(Context context, String words) {
        TextView title = text(context, words, 22, TITLE);
        title.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        return title;
    }

    private static GradientDrawable box(Context context, int fill, int edge, float width) {
        GradientDrawable box = new GradientDrawable();
        box.setColor(fill);
        box.setCornerRadius(dp(context, 10));
        box.setStroke(dp(context, width), edge);
        return box;
    }

    /** Blue for what most people want, plain for the rest. A controller's place has a white edge. */
    static Button button(Context context, String words, boolean main, View.OnClickListener action) {
        int fill = main ? BLUE : PLAIN;
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[]{-android.R.attr.state_enabled}, box(context, 0xff141b27, 0xff263246, 1));
        states.addState(new int[]{android.R.attr.state_focused}, box(context, fill, Color.WHITE, 2));
        states.addState(new int[0], box(context, fill, main ? BLUE : PLAIN_EDGE, 1));
        Button button = new Button(context);
        button.setText(words);
        button.setAllCaps(false);
        button.setTextSize(16);
        button.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        button.setTextColor(new ColorStateList(new int[][]{{-android.R.attr.state_enabled}, {}}, new int[]{0xff607080, Color.WHITE}));
        button.setBackground(new RippleDrawable(ColorStateList.valueOf(0x40ffffff), states, null));
        button.setStateListAnimator(null);
        button.setMinHeight(dp(context, 48));
        button.setPadding(dp(context, 16), dp(context, 8), dp(context, 16), dp(context, 8));
        button.setOnClickListener(action);
        return button;
    }

    static LinearLayout.LayoutParams under(Context context, float gap) {
        LinearLayout.LayoutParams place = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        place.topMargin = dp(context, gap);
        return place;
    }

    static GradientDrawable background() {
        return new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{TOP, BOTTOM});
    }

    /** A whole screen of `content`, in the middle and no wider than reads well; it scrolls where it doesn't fit. */
    static void screen(Activity activity, LinearLayout content) {
        int margin = dp(activity, 24), wide = dp(activity, 460), room = activity.getResources().getDisplayMetrics().widthPixels;
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(margin, margin, margin, margin);
        LinearLayout middle = new LinearLayout(activity);
        middle.setGravity(Gravity.CENTER);
        middle.addView(content, new LinearLayout.LayoutParams(Math.min(wide, room), ViewGroup.LayoutParams.WRAP_CONTENT));
        ScrollView scroll = new ScrollView(activity);
        scroll.setFillViewport(true);
        scroll.setFitsSystemWindows(true);
        scroll.setBackground(background());
        scroll.addView(middle);
        activity.setContentView(scroll);
    }

    /** A pop-up: its title, what it says, and its buttons beside each other, the main one last. */
    static Dialog popup(Context context, String title, String words, Button... buttons) {
        int pad = dp(context, 20);
        LinearLayout panel = new LinearLayout(context);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(pad, pad, pad, pad);
        GradientDrawable back = background();
        back.setCornerRadius(dp(context, 14));
        back.setStroke(dp(context, 1), BORDER);
        panel.addView(title(context, title));
        panel.addView(text(context, words, 16, TEXT), under(context, 10));
        LinearLayout row = new LinearLayout(context);
        for (Button button : buttons) {
            LinearLayout.LayoutParams place = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1);
            if (row.getChildCount() > 0) place.leftMargin = dp(context, 12);
            row.addView(button, place);
        }
        panel.addView(row, under(context, 20));
        ScrollView scroll = new ScrollView(context);
        scroll.setBackground(back);
        scroll.addView(panel);
        Dialog dialog = new Dialog(context);
        dialog.requestWindowFeature(android.view.Window.FEATURE_NO_TITLE);
        dialog.setContentView(scroll);
        dialog.getWindow().setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        dialog.getWindow().setDimAmount(0.7f);
        android.util.DisplayMetrics screen = context.getResources().getDisplayMetrics();
        dialog.getWindow().setLayout(Math.min(dp(context, 400), Math.min(screen.widthPixels, screen.heightPixels) - 2 * pad), ViewGroup.LayoutParams.WRAP_CONTENT);
        return dialog;
    }

    /** One question or note: `no` may be null. */
    static void ask(Context context, String title, String words, String no, String yes, Runnable then) {
        Dialog[] shown = new Dialog[1];
        Button sure = button(context, yes, true, v -> {
            shown[0].dismiss();
            if (then != null) then.run();
        });
        Button cancel = no == null ? null : button(context, no, false, v -> shown[0].dismiss());
        shown[0] = cancel == null ? popup(context, title, words, sure) : popup(context, title, words, cancel, sure);
        shown[0].show();
    }
}

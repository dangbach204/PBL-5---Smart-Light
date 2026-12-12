// Copyright 2020 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

package com.espressif.ui.adapters;

import android.app.Activity;
import android.content.Intent;
import android.content.DialogInterface;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.InputFilter;
import android.text.InputType;
import android.text.Editable;
import android.text.TextWatcher;
import android.text.TextUtils;
import android.util.Log;
import android.view.LayoutInflater;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.CompoundButton;
import android.widget.EditText;
import android.widget.ImageView;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.RelativeLayout;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.widget.SwitchCompat;
import androidx.core.widget.ContentLoadingProgressBar;
import androidx.recyclerview.widget.RecyclerView;

import com.aar.tapholdupbutton.TapHoldUpButton;
import com.espressif.AppConstants;
import com.espressif.NetworkApiManager;
import com.espressif.EspApplication;
import com.espressif.SmartLightWebClient;
import com.espressif.cloudapi.ApiResponseListener;
import com.espressif.rainmaker.R;
import com.espressif.ui.activities.EspDeviceActivity;
import com.espressif.ui.activities.ImageUploadActivity;
import com.espressif.ui.models.Device;
import com.espressif.ui.models.EspNode;
import com.espressif.ui.models.Param;
import com.espressif.ui.widgets.EspDropDown;
import com.espressif.ui.widgets.PaletteBar;
import com.espressif.ui.widgets.PaintGridView;
import com.google.gson.JsonObject;
import com.larswerkman.holocolorpicker.ColorPicker;
import com.google.android.material.card.MaterialCardView;
import com.warkiz.tickseekbar.OnSeekChangeListener;
import com.warkiz.tickseekbar.SeekParams;
import com.warkiz.tickseekbar.TickSeekBar;

import java.util.ArrayList;
import java.util.Iterator;

public class ParamAdapter extends RecyclerView.Adapter<RecyclerView.ViewHolder> {

    private final String TAG = ParamAdapter.class.getSimpleName();

    private final int VIEW_TYPE_PARAM = 1;
    private final int VIEW_TYPE_PUSH_BTN_BIG = 2;
    private final int VIEW_TYPE_HUE = 3;
    private final int VIEW_TYPE_EFFECT = 4;
    private final int VIEW_TYPE_MODE = 5;

    private Activity context;
    private Device device;
    private ArrayList<Param> params;
    private Param characterParam, modeEffectParam;
    private String paintHex;
    private boolean paintLoading, paintSaving, paintDirty;
    private int paintBrush = 0xFFFF3B3B;
    private boolean paintErasing;
    private String textDraft;
    private NetworkApiManager networkApiManager;
    private String nodeId, deviceName;

    public ParamAdapter(Activity context, Device device, ArrayList<Param> paramList) {
        this.context = context;
        this.device = device;
        this.nodeId = device.getNodeId();
        this.deviceName = device.getDeviceName();
        networkApiManager = new NetworkApiManager(context.getApplicationContext());
        this.params = arrangeParamList(paramList);
    }

    @Override
    public RecyclerView.ViewHolder onCreateViewHolder(ViewGroup parent, int viewType) {

        LayoutInflater layoutInflater = LayoutInflater.from(context);
        switch (viewType) {

            case VIEW_TYPE_MODE:
                return new ModeViewHolder(layoutInflater.inflate(R.layout.item_param_mode, parent, false));

            case VIEW_TYPE_EFFECT:
                return new EffectViewHolder(layoutInflater.inflate(R.layout.item_param_effect, parent, false));

            case VIEW_TYPE_PUSH_BTN_BIG:
                View switchView = layoutInflater.inflate(R.layout.item_param_switch, parent, false);
                return new SwitchViewHolder(switchView);

            case VIEW_TYPE_HUE:
                View hueView = layoutInflater.inflate(R.layout.item_param_hue, parent, false);
                return new HueViewHolder(hueView);

            case VIEW_TYPE_PARAM:
            default:
                View paramView = layoutInflater.inflate(R.layout.item_param, parent, false);
                return new ParamViewHolder(paramView);
        }
    }

    @Override
    public int getItemViewType(int position) {

        Param param = params.get(position);

        if (param != null) {

            String dataType = param.getDataType();

            if (isCombinedMode(param)) return VIEW_TYPE_MODE;

            if ("Effect".equalsIgnoreCase(param.getName())
                    && AppConstants.UI_TYPE_DROP_DOWN.equalsIgnoreCase(param.getUiType())
                    && "string".equalsIgnoreCase(dataType)
                    && param.getValidStrings() != null && !param.getValidStrings().isEmpty()) {
                return VIEW_TYPE_EFFECT;
            }

            if (AppConstants.UI_TYPE_HUE_CIRCLE.equalsIgnoreCase(param.getUiType())) {

                return VIEW_TYPE_HUE;

            } else if (AppConstants.UI_TYPE_PUSH_BTN_BIG.equalsIgnoreCase(param.getUiType())
                    && (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("bool") || dataType.equalsIgnoreCase("boolean")))) {

                return VIEW_TYPE_PUSH_BTN_BIG;
            }
        }
        return VIEW_TYPE_PARAM;
    }

    @Override
    public void onBindViewHolder(@NonNull final RecyclerView.ViewHolder holder, int position) {

        final Param param = params.get(position);

        if (holder.getItemViewType() == VIEW_TYPE_MODE) {
            displayModeSelector((ModeViewHolder) holder, param);
        } else if (holder.getItemViewType() == VIEW_TYPE_EFFECT) {
            displayEffects((EffectViewHolder) holder, param);
        } else if (holder.getItemViewType() == VIEW_TYPE_PARAM) {

            final ParamViewHolder paramViewHolder = (ParamViewHolder) holder;
            String dataType = param.getDataType();

            if (AppConstants.UI_TYPE_SLIDER.equalsIgnoreCase(param.getUiType())) {

                if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("int")
                        || dataType.equalsIgnoreCase("integer")
                        || dataType.equalsIgnoreCase("float")
                        || dataType.equalsIgnoreCase("double"))) {

                    int max = param.getMaxBounds();
                    int min = param.getMinBounds();

                    if ((min < max)) {

                        displaySlider(paramViewHolder, param, position);
                    } else {
                        displayLabel(paramViewHolder, param, position);
                    }
                }
            } else if (AppConstants.UI_TYPE_HUE_SLIDER.equalsIgnoreCase(param.getUiType())) {

                displayPalette(paramViewHolder, param, position);

            } else if (AppConstants.UI_TYPE_TOGGLE.equalsIgnoreCase(param.getUiType())) {

                if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("bool")
                        || dataType.equalsIgnoreCase("boolean"))) {

                    displayToggle(paramViewHolder, param);

                } else {
                    displayLabel(paramViewHolder, param, position);
                }

            } else if (AppConstants.UI_TYPE_TRIGGER.equalsIgnoreCase(param.getUiType())) {

                if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("bool")
                        || dataType.equalsIgnoreCase("boolean"))) {

                    displayTrigger(paramViewHolder, param);

                } else {
                    displayLabel(paramViewHolder, param, position);
                }

            } else if (AppConstants.UI_TYPE_DROP_DOWN.equalsIgnoreCase(param.getUiType())) {

                if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("string"))) {

                    displaySpinner(paramViewHolder, param, position);

                } else if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("int")
                        || dataType.equalsIgnoreCase("integer"))) {

                    int max = param.getMaxBounds();
                    int min = param.getMinBounds();
                    int stepCount = (int) param.getStepCount();
                    if (stepCount == 0) {
                        stepCount = 1;
                    }
                    ArrayList<String> spinnerValues = new ArrayList<>();
                    for (int i = min; i <= max; i = i + stepCount) {
                        spinnerValues.add(String.valueOf(i));
                    }

                    if ((min < max)) {
                        displaySpinner(paramViewHolder, param, position);
                    } else {
                        if (spinnerValues.size() > 0) {
                            displaySpinner(paramViewHolder, param, position);
                        } else {
                            displayLabel(paramViewHolder, param, position);
                        }
                    }
                } else {
                    displayLabel(paramViewHolder, param, position);
                }
            } else {
                displayLabel(paramViewHolder, param, position);
            }
        } else if (holder.getItemViewType() == VIEW_TYPE_PUSH_BTN_BIG) {

            final SwitchViewHolder switchViewHolder = (SwitchViewHolder) holder;

            if (param.getSwitchStatus()) {
                switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_on);
            } else {
                switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_off);
            }

            if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)) {

                if (((EspDeviceActivity) context).isNodeOnline()) {

                    switchViewHolder.ivSwitch.setAlpha(1f);
                    switchViewHolder.ivSwitch.setEnabled(true);

                    switchViewHolder.ivSwitch.setOnClickListener(new View.OnClickListener() {

                        @Override
                        public void onClick(View v) {
                            ((EspDeviceActivity) context).stopUpdateValueTask();
                            ((EspDeviceActivity) context).showParamUpdateLoading("Updating...");

                            JsonObject jsonParam = new JsonObject();
                            JsonObject body = new JsonObject();

                            jsonParam.addProperty(param.getName(), !param.getSwitchStatus());
                            body.add(deviceName, jsonParam);

                            networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                                @Override
                                public void onSuccess(Bundle data) {
                                    param.setSwitchStatus(!param.getSwitchStatus());
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                    ((EspDeviceActivity) context).hideParamUpdateLoading();
                                    if (param.getSwitchStatus()) {
                                        switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_on);
                                    } else {
                                        switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_off);
                                    }
                                }

                                @Override
                                public void onResponseFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                    ((EspDeviceActivity) context).hideParamUpdateLoading();
                                    if (param.getSwitchStatus()) {
                                        switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_on);
                                    } else {
                                        switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_off);
                                    }
                                }

                                @Override
                                public void onNetworkFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                    ((EspDeviceActivity) context).hideParamUpdateLoading();
                                    if (param.getSwitchStatus()) {
                                        switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_on);
                                    } else {
                                        switchViewHolder.ivSwitch.setImageResource(R.drawable.ic_switch_off);
                                    }
                                }
                            });
                        }
                    });
                } else {
                    switchViewHolder.ivSwitch.setAlpha(0.5f);
                    switchViewHolder.ivSwitch.setEnabled(false);
                }
            } else {
                switchViewHolder.ivSwitch.setEnabled(false);
            }

        } else if (holder.getItemViewType() == VIEW_TYPE_HUE) {

            final HueViewHolder hueViewHolder = (HueViewHolder) holder;

            int hueColor = (int) param.getValue();

            float[] hsv = new float[3];
            hsv[0] = hueColor;
            hsv[1] = 10.0f;
            hsv[2] = 10.0f;

            Log.e(TAG, "hsv[0] : " + hsv[0]);
            int mCurrentIntColor = Color.HSVToColor(hsv);
            hueViewHolder.colorPickerView.setShowOldCenterColor(false);
            hueViewHolder.colorPickerView.setColor(mCurrentIntColor);

            if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)) {

                if (((EspDeviceActivity) context).isNodeOnline()) {

                    hueViewHolder.colorPickerView.setAlpha(1f);
                    hueViewHolder.colorPickerView.setEnabled(true);

                    hueViewHolder.colorPickerView.setOnColorChangedListener(new ColorPicker.OnColorChangedListener() {

                        @Override
                        public void onColorChanged(int color) {
                            Log.e(TAG, "====================== onColorChanged : Stop updates");
                            ((EspDeviceActivity) context).stopUpdateValueTask();
                        }
                    });

                    hueViewHolder.colorPickerView.setOnColorSelectedListener(new ColorPicker.OnColorSelectedListener() {
                        @Override
                        public void onColorSelected(int color) {
                            Log.e(TAG, "====================== onColorSelected : " + color);
                            Log.e(TAG, "Color  : " + hueViewHolder.colorPickerView.getColor());
                            float[] newHsv = new float[3];
                            Color.colorToHSV(color, newHsv);
                            int hue = (int) newHsv[0];
                            Log.e(TAG, "New Hue color : " + hue);

                            JsonObject jsonParam = new JsonObject();
                            JsonObject body = new JsonObject();
                            jsonParam.addProperty(param.getName(), hue);
                            body.add(deviceName, jsonParam);

                            ((EspDeviceActivity) context).stopUpdateValueTask();
                            ((EspDeviceActivity) context).showParamUpdateLoading("Updating...");
                            Log.e(TAG, "Body : " + body.toString());

                            networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                                @Override
                                public void onSuccess(Bundle data) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                    ((EspDeviceActivity) context).hideParamUpdateLoading();
                                }

                                @Override
                                public void onResponseFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                    ((EspDeviceActivity) context).hideParamUpdateLoading();
                                }

                                @Override
                                public void onNetworkFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                    ((EspDeviceActivity) context).hideParamUpdateLoading();
                                }
                            });
                        }
                    });
                } else {
                    hueViewHolder.colorPickerView.setAlpha(0.5f);
                    hueViewHolder.colorPickerView.setEnabled(false);
                    hueViewHolder.colorPickerView.setOnColorChangedListener(null);
                    hueViewHolder.colorPickerView.setOnColorChangedListener(null);
                }
            } else {
                hueViewHolder.colorPickerView.setEnabled(false);
                hueViewHolder.colorPickerView.setOnColorChangedListener(null);
                hueViewHolder.colorPickerView.setOnColorChangedListener(null);
            }
        }
    }

    @Override
    public int getItemCount() {
        return params.size();
    }

    public void updateList(ArrayList<Param> paramList) {

        this.params = arrangeParamList(paramList);
        notifyDataSetChanged();
    }

    private ArrayList<Param> arrangeParamList(ArrayList<Param> paramList) {

        paramList = new ArrayList<>(paramList);
        characterParam = null;
        modeEffectParam = null;
        boolean hasMode = false;
        for (Param p : paramList) {
            if ("Mode".equals(p.getName()) && p.getValidStrings() != null
                    && p.getValidStrings().contains("Nhân vật")
                    && p.getValidStrings().contains("Hiệu ứng")) hasMode = true;
            else if ("Character".equals(p.getName())) characterParam = p;
            else if ("Effect".equals(p.getName())) modeEffectParam = p;
        }
        if (hasMode && characterParam != null && modeEffectParam != null
                && characterParam.getValidStrings() != null && modeEffectParam.getValidStrings() != null) {
            paramList.remove(characterParam);
            paramList.remove(modeEffectParam);
        } else {
            characterParam = null;
            modeEffectParam = null;
        }

        int firstParamIndex = -1;
        for (int i = 0; i < paramList.size(); i++) {

            Param param = paramList.get(i);
            if (param != null && AppConstants.UI_TYPE_HUE_CIRCLE.equalsIgnoreCase(param.getUiType())) {
                firstParamIndex = i;
                break;
            }
        }

        if (firstParamIndex != -1) {
            Param paramToBeMoved = paramList.remove(firstParamIndex);
            paramList.add(0, paramToBeMoved);
        } else {

            for (int i = 0; i < paramList.size(); i++) {

                Param param = paramList.get(i);
                if (param != null) {
                    String dataType = param.getDataType();
                    if (AppConstants.UI_TYPE_PUSH_BTN_BIG.equalsIgnoreCase(param.getUiType())
                            && (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("bool") || dataType.equalsIgnoreCase("boolean")))) {
                        firstParamIndex = i;
                        break;
                    }
                }
            }

            if (firstParamIndex != -1) {
                Param paramToBeMoved = paramList.remove(firstParamIndex);
                paramList.add(0, paramToBeMoved);
            }
        }

        Iterator<Param> paramIterator = paramList.iterator();
        while (paramIterator.hasNext()) {
            Param p = paramIterator.next();
            if (p.getUiType() != null && p.getUiType().equals(AppConstants.UI_TYPE_HIDDEN)) {
                paramIterator.remove();
            }
        }
        return paramList;
    }

    private boolean isCombinedMode(Param param) {
        return "Mode".equals(param.getName()) && characterParam != null && modeEffectParam != null;
    }

    private void displayPalette(ParamViewHolder paramViewHolder, final Param param, final int position) {

        paramViewHolder.rlUiTypeSlider.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeSwitch.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeLabel.setVisibility(View.GONE);
        paramViewHolder.rlPalette.setVisibility(View.VISIBLE);
        paramViewHolder.rlUiTypeDropDown.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeTrigger.setVisibility(View.GONE);

        paramViewHolder.tvLabelPalette.setText(param.getName());
        paramViewHolder.paletteBar.setColor((int) param.getValue());
        paramViewHolder.paletteBar.setThumbCircleRadius(17);
        paramViewHolder.paletteBar.setTrackMarkHeight(10);
        if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)) {

            if (((EspDeviceActivity) context).isNodeOnline()) {

                paramViewHolder.paletteBar.setEnabled(true);
                paramViewHolder.paletteBar.setListener(new PaletteBar.PaletteBarListener() {
                    @Override
                    public void onColorSelected(int colorInt) {

                        ((EspDeviceActivity) context).stopUpdateValueTask();
                        JsonObject jsonParam = new JsonObject();
                        JsonObject body = new JsonObject();

                        jsonParam.addProperty(param.getName(), colorInt);
                        body.add(deviceName, jsonParam);
                        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                            @Override
                            public void onSuccess(Bundle data) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onResponseFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onNetworkFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }
                        });
                    }
                });
            } else {
                paramViewHolder.paletteBar.setEnabled(false);
            }
        }
    }

    private void displaySlider(final ParamViewHolder paramViewHolder, final Param param, final int position) {

        paramViewHolder.rlUiTypeSlider.setVisibility(View.VISIBLE);
        paramViewHolder.rlUiTypeSwitch.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeLabel.setVisibility(View.GONE);
        paramViewHolder.rlPalette.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeDropDown.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeTrigger.setVisibility(View.GONE);

        double sliderValue = param.getValue();
        paramViewHolder.tvSliderName.setText(param.getName());
        float max = param.getMaxBounds();
        float min = param.getMinBounds();
        String dataType = param.getDataType();

        if (AppConstants.PARAM_TYPE_CCT.equals(param.getParamType())) {

            paramViewHolder.ivSliderStart.setImageResource(R.drawable.ic_cct_low);
            paramViewHolder.ivSliderEnd.setImageResource(R.drawable.ic_cct_high);
            paramViewHolder.ivSliderStart.setVisibility(View.VISIBLE);
            paramViewHolder.ivSliderEnd.setVisibility(View.VISIBLE);

        } else if (AppConstants.PARAM_TYPE_BRIGHTNESS.equals(param.getParamType())) {

            paramViewHolder.ivSliderStart.setImageResource(R.drawable.ic_brightness_low);
            paramViewHolder.ivSliderEnd.setImageResource(R.drawable.ic_brightness_high);
            paramViewHolder.ivSliderStart.setVisibility(View.VISIBLE);
            paramViewHolder.ivSliderEnd.setVisibility(View.VISIBLE);

        } else if (AppConstants.PARAM_TYPE_SATURATION.equals(param.getParamType())) {

            paramViewHolder.ivSliderStart.setImageResource(R.drawable.ic_saturation_low);
            paramViewHolder.ivSliderEnd.setImageResource(R.drawable.ic_saturation_high);
            paramViewHolder.ivSliderStart.setVisibility(View.VISIBLE);
            paramViewHolder.ivSliderEnd.setVisibility(View.VISIBLE);

        } else {
            paramViewHolder.ivSliderStart.setVisibility(View.GONE);
            paramViewHolder.ivSliderEnd.setVisibility(View.GONE);
        }

        if (dataType.equalsIgnoreCase("int") || dataType.equalsIgnoreCase("integer")) {

            paramViewHolder.intSlider.setVisibility(View.VISIBLE);
            paramViewHolder.floatSlider.setVisibility(View.GONE);

            paramViewHolder.intSlider.setMax(max);
            paramViewHolder.intSlider.setMin(min);
            paramViewHolder.intSlider.setTickCount(2);

            if (sliderValue < min) {

                paramViewHolder.intSlider.setProgress(min);

            } else if (sliderValue > max) {

                paramViewHolder.intSlider.setProgress(max);

            } else {
                paramViewHolder.intSlider.setProgress((int) sliderValue);
            }

            if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)) {

                if (((EspDeviceActivity) context).isNodeOnline()) {

                    paramViewHolder.intSlider.setEnabled(true);

                    paramViewHolder.intSlider.setOnSeekChangeListener(new OnSeekChangeListener() {

                        @Override
                        public void onSeeking(SeekParams seekParams) {
                        }

                        @Override
                        public void onStartTrackingTouch(TickSeekBar seekBar) {
                            ((EspDeviceActivity) context).stopUpdateValueTask();
                        }

                        @Override
                        public void onStopTrackingTouch(TickSeekBar seekBar) {

                            int progress = seekBar.getProgress();
                            int finalProgress = progress;

                            JsonObject jsonParam = new JsonObject();
                            JsonObject body = new JsonObject();

                            jsonParam.addProperty(param.getName(), finalProgress);
                            body.add(deviceName, jsonParam);

                            networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                                @Override
                                public void onSuccess(Bundle data) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }

                                @Override
                                public void onResponseFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }

                                @Override
                                public void onNetworkFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }
                    });

                } else {

                    paramViewHolder.intSlider.setEnabled(false);
                }

            } else {

                paramViewHolder.intSlider.setOnTouchListener(new View.OnTouchListener() {
                    @Override
                    public boolean onTouch(View v, MotionEvent event) {
                        return true;
                    }
                });
            }
        } else {

            paramViewHolder.intSlider.setVisibility(View.GONE);
            paramViewHolder.floatSlider.setVisibility(View.VISIBLE);

            paramViewHolder.floatSlider.setMax(max);
            paramViewHolder.floatSlider.setMin(min);
            paramViewHolder.floatSlider.setTickCount(2);

            if (sliderValue < min) {

                paramViewHolder.floatSlider.setProgress(min);

            } else if (sliderValue > max) {

                paramViewHolder.floatSlider.setProgress(max);

            } else {
                paramViewHolder.floatSlider.setProgress((float) sliderValue);
            }

            if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)) {

                if (((EspDeviceActivity) context).isNodeOnline()) {

                    paramViewHolder.floatSlider.setEnabled(true);

                    paramViewHolder.floatSlider.setOnSeekChangeListener(new OnSeekChangeListener() {

                        @Override
                        public void onSeeking(SeekParams seekParams) {
                        }

                        @Override
                        public void onStartTrackingTouch(TickSeekBar seekBar) {
                            ((EspDeviceActivity) context).stopUpdateValueTask();
                        }

                        @Override
                        public void onStopTrackingTouch(TickSeekBar seekBar) {

                            float progress = seekBar.getProgressFloat();
                            float finalProgress = progress;

                            JsonObject jsonParam = new JsonObject();
                            JsonObject body = new JsonObject();

                            jsonParam.addProperty(param.getName(), finalProgress);
                            body.add(deviceName, jsonParam);

                            networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                                @Override
                                public void onSuccess(Bundle data) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }

                                @Override
                                public void onResponseFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }

                                @Override
                                public void onNetworkFailure(Exception exception) {
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }
                    });

                } else {
                    paramViewHolder.floatSlider.setEnabled(false);
                }

            } else {

                paramViewHolder.floatSlider.setOnTouchListener(new View.OnTouchListener() {
                    @Override
                    public boolean onTouch(View v, MotionEvent event) {
                        return true;
                    }
                });
            }
        }
    }

    private void displayToggle(final ParamViewHolder paramViewHolder, final Param param) {

        paramViewHolder.rlUiTypeSlider.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeSwitch.setVisibility(View.VISIBLE);
        paramViewHolder.rlUiTypeLabel.setVisibility(View.GONE);
        paramViewHolder.rlPalette.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeDropDown.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeTrigger.setVisibility(View.GONE);

        paramViewHolder.tvSwitchName.setText(param.getName());
        paramViewHolder.tvSwitchStatus.setVisibility(View.VISIBLE);

        if (param.getSwitchStatus()) {

            paramViewHolder.tvSwitchStatus.setText(R.string.text_on);

        } else {
            paramViewHolder.tvSwitchStatus.setText(R.string.text_off);
        }

        if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)) {

            paramViewHolder.toggleSwitch.setVisibility(View.VISIBLE);
            paramViewHolder.toggleSwitch.setOnCheckedChangeListener(null);
            paramViewHolder.toggleSwitch.setChecked(param.getSwitchStatus());

            if (((EspDeviceActivity) context).isNodeOnline()) {

                paramViewHolder.toggleSwitch.setEnabled(true);

                paramViewHolder.toggleSwitch.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {

                    @Override
                    public void onCheckedChanged(CompoundButton buttonView, boolean isChecked) {

                        ((EspDeviceActivity) context).stopUpdateValueTask();

                        if (isChecked) {

                            paramViewHolder.tvSwitchStatus.setText(R.string.text_on);

                        } else {
                            paramViewHolder.tvSwitchStatus.setText(R.string.text_off);
                        }

                        JsonObject jsonParam = new JsonObject();
                        JsonObject body = new JsonObject();

                        jsonParam.addProperty(param.getName(), isChecked);
                        body.add(deviceName, jsonParam);

                        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                            @Override
                            public void onSuccess(Bundle data) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onResponseFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onNetworkFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }
                        });
                    }
                });

            } else {
                paramViewHolder.toggleSwitch.setEnabled(false);
            }

        } else {

            paramViewHolder.toggleSwitch.setVisibility(View.GONE);
        }
    }

    private void displayTrigger(final ParamViewHolder paramViewHolder, final Param param) {

        paramViewHolder.rlUiTypeSlider.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeSwitch.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeLabel.setVisibility(View.GONE);
        paramViewHolder.rlPalette.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeDropDown.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeTrigger.setVisibility(View.VISIBLE);

        paramViewHolder.tvTriggerName.setText(param.getName());

        if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)) {

            if (((EspDeviceActivity) context).isNodeOnline()) {

                paramViewHolder.btnTrigger.setAlpha(1f);
                paramViewHolder.btnTrigger.setEnabled(true);
                paramViewHolder.btnTrigger.setClickable(true);
                paramViewHolder.btnTrigger.enableLongHold(true);
                paramViewHolder.btnTrigger.setOnButtonClickListener(new TapHoldUpButton.OnButtonClickListener() {

                    @Override
                    public void onLongHoldStart(View v) {
                    }

                    @Override
                    public void onLongHoldEnd(View v) {
                        ((EspDeviceActivity) context).stopUpdateValueTask();
                        JsonObject jsonParam = new JsonObject();
                        JsonObject body = new JsonObject();

                        jsonParam.addProperty(param.getName(), true);
                        body.add(deviceName, jsonParam);

                        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                            @Override
                            public void onSuccess(Bundle data) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onResponseFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onNetworkFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }
                        });
                    }

                    @Override
                    public void onClick(View v) {
                        ((EspDeviceActivity) context).stopUpdateValueTask();
                        JsonObject jsonParam = new JsonObject();
                        JsonObject body = new JsonObject();

                        jsonParam.addProperty(param.getName(), true);
                        body.add(deviceName, jsonParam);

                        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                            @Override
                            public void onSuccess(Bundle data) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onResponseFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }

                            @Override
                            public void onNetworkFailure(Exception exception) {
                                ((EspDeviceActivity) context).startUpdateValueTask();
                            }
                        });
                    }
                });

            } else {
                paramViewHolder.btnTrigger.setAlpha(0.3f);
                paramViewHolder.btnTrigger.setEnabled(false);
                paramViewHolder.btnTrigger.setClickable(false);
                paramViewHolder.btnTrigger.enableLongHold(false);
                paramViewHolder.btnTrigger.setOnButtonClickListener(null);
            }

        } else {
            paramViewHolder.btnTrigger.setVisibility(View.GONE);
        }
    }

    private void displayLabel(final ParamViewHolder paramViewHolder, final Param param, final int position) {

        paramViewHolder.rlUiTypeSlider.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeSwitch.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeLabel.setVisibility(View.VISIBLE);
        paramViewHolder.rlPalette.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeDropDown.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeTrigger.setVisibility(View.GONE);

        paramViewHolder.tvLabelName.setText(param.getName());
        paramViewHolder.tvLabelValue.setText(param.getLabelValue());

        if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE) && ((EspDeviceActivity) context).isNodeOnline()) {

            paramViewHolder.btnEdit.setVisibility(View.VISIBLE);

            paramViewHolder.btnEdit.setOnClickListener(new View.OnClickListener() {

                @Override
                public void onClick(View v) {
                    askForNewValue(paramViewHolder, param, position);
                }
            });

        } else {

            paramViewHolder.btnEdit.setVisibility(View.GONE);
        }
    }

    private void displayModeSelector(final ModeViewHolder holder, final Param modeParam) {
        String mode = modeParam.getLabelValue();
        holder.current.setText(TextUtils.isEmpty(mode) ? "Chọn chế độ" : mode);
        holder.tabs.removeAllViews();
        holder.grid.removeAllViews();
        holder.progress.setVisibility(View.GONE);
        holder.gapSection.setVisibility("Nhạc: cột nhạc".equals(mode) ? View.VISIBLE : View.GONE);
        holder.paintSection.setVisibility("Bảng màu".equals(mode) ? View.VISIBLE : View.GONE);
        holder.clockSection.setVisibility("Đồng hồ".equals(mode) ? View.VISIBLE : View.GONE);
        holder.imageSection.setVisibility("Ảnh".equals(mode) ? View.VISIBLE : View.GONE);
        holder.textSection.setVisibility("Chữ chạy".equals(mode) ? View.VISIBLE : View.GONE);
        boolean canWrite = modeParam.getProperties() != null
                && modeParam.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)
                && ((EspDeviceActivity) context).isNodeOnline();
        for (String option : modeParam.getValidStrings()) {
            boolean selected = option.equals(mode);
            TextView tab = new TextView(context);
            tab.setText(option);
            tab.setTextSize(14);
            tab.setTypeface(null, Typeface.BOLD);
            tab.setGravity(android.view.Gravity.CENTER);
            tab.setPadding(effectDp(16), effectDp(10), effectDp(16), effectDp(10));
            tab.setTextColor(selected ? 0xFF2A1A00 : 0xFFA39DC8);
            GradientDrawable background = new GradientDrawable();
            background.setColor(selected ? 0xFFFFB547 : 0xFF1E1A36);
            background.setCornerRadius(effectDp(22));
            background.setStroke(effectDp(1), selected ? 0xFFFFB547 : 0xFF3C3560);
            tab.setBackground(background);
            LinearLayout.LayoutParams tabParams = new LinearLayout.LayoutParams(-2, -2);
            tabParams.rightMargin = effectDp(8);
            holder.tabs.addView(tab, tabParams);
            tab.setContentDescription(option + (selected ? ", đang chọn" : ""));
            tab.setEnabled(canWrite && !selected);
            tab.setOnClickListener(v -> sendModeSelection(holder, modeParam, modeParam, option));
        }

        if ("Nhạc: cột nhạc".equals(mode)) displayGapOptions(holder, canWrite);
        if ("Bảng màu".equals(mode)) displayPaintBoard(holder, canWrite);
        if ("Đồng hồ".equals(mode)) {
            holder.clockSync.setEnabled(canWrite);
            holder.clockSync.setOnClickListener(v -> syncClock(holder));
        }
        if ("Ảnh".equals(mode)) {
            holder.imagePick.setEnabled(canWrite);
            holder.imagePick.setOnClickListener(v -> {
                Intent intent = new Intent(context, ImageUploadActivity.class);
                intent.putExtra("node_id", nodeId);
                context.startActivity(intent);
            });
        }
        if ("Chữ chạy".equals(mode)) displayTextControls(holder, canWrite);

        Param choices = "Nhân vật".equals(mode) ? characterParam
                : "Hiệu ứng".equals(mode) ? modeEffectParam : null;
        if (choices == null) {
            holder.gridTitle.setVisibility(View.GONE);
            holder.grid.setVisibility(View.GONE);
            return;
        }
        holder.gridTitle.setVisibility(View.VISIBLE);
        holder.grid.setVisibility(View.VISIBLE);
        holder.gridTitle.setText("Nhân vật".equals(mode) ? "CHỌN NHÂN VẬT" : "CHỌN HIỆU ỨNG");
        String current = choices.getLabelValue();
        boolean canChoose = canWrite && choices.getProperties() != null
                && choices.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE);
        ArrayList<String> options = choices.getValidStrings();
        for (int i = 0; i < options.size(); i += 2) {
            LinearLayout row = new LinearLayout(context);
            LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(-1, -2);
            rowParams.topMargin = effectDp(i == 0 ? 0 : 10);
            holder.grid.addView(row, rowParams);
            for (int j = i; j < Math.min(i + 2, options.size()); j++) {
                final String option = options.get(j);
                boolean selected = option.equals(current);
                MaterialCardView card = new MaterialCardView(context);
                card.setRadius(effectDp(14));
                card.setCardElevation(0);
                card.setCardBackgroundColor(0xFF1E1A36);
                card.setStrokeWidth(effectDp(selected ? 2 : 1));
                card.setStrokeColor(selected ? 0xFFFFB547 : 0xFF3C3560);
                LinearLayout.LayoutParams cardParams = new LinearLayout.LayoutParams(0, -2, 1);
                if (j > i) cardParams.leftMargin = effectDp(10);
                row.addView(card, cardParams);
                LinearLayout content = new LinearLayout(context);
                content.setOrientation(LinearLayout.VERTICAL);
                content.setPadding(effectDp(9), effectDp(9), effectDp(9), effectDp(11));
                card.addView(content);
                if (choices == characterParam) {
                    TextView art = new TextView(context);
                    art.setText(characterArt(option));
                    art.setTextSize(30);
                    art.setGravity(android.view.Gravity.CENTER);
                    art.setBackgroundColor(0xFF14112A);
                    content.addView(art, new LinearLayout.LayoutParams(-1, effectDp(52)));
                } else {
                    View art = new View(context);
                    GradientDrawable gradient = new GradientDrawable(
                            GradientDrawable.Orientation.LEFT_RIGHT, effectColors(option));
                    gradient.setCornerRadius(effectDp(8));
                    art.setBackground(gradient);
                    content.addView(art, new LinearLayout.LayoutParams(-1, effectDp(52)));
                }
                TextView title = new TextView(context);
                title.setText(option);
                title.setTextColor(0xFFF2EFFD);
                title.setTextSize(13);
                title.setTypeface(null, Typeface.BOLD);
                title.setGravity(android.view.Gravity.CENTER);
                title.setMaxLines(2);
                LinearLayout.LayoutParams titleParams = new LinearLayout.LayoutParams(-1, effectDp(38));
                titleParams.topMargin = effectDp(5);
                content.addView(title, titleParams);
                card.setContentDescription(option + (selected ? ", đang chọn" : ""));
                card.setEnabled(canChoose && !selected);
                card.setOnClickListener(v -> sendModeSelection(holder, modeParam, choices, option));
            }
        }
    }

    private Device textDevice() {
        EspNode node = ((EspApplication) context.getApplicationContext()).nodeMap.get(nodeId);
        if (node == null || node.getDevices() == null) return null;
        for (Device candidate : node.getDevices())
            if ("SmartLight Text".equals(candidate.getDeviceName())) return candidate;
        return null;
    }

    private void displayTextControls(ModeViewHolder holder, boolean canWrite) {
        Device textDevice = textDevice();
        Param textParam = null;
        if (textDevice != null && textDevice.getParams() != null)
            for (Param p : textDevice.getParams()) if ("Text".equals(p.getName())) textParam = p;
        boolean enabled = canWrite && textParam != null && textParam.getProperties() != null
                && textParam.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE);
        if (textDraft == null) textDraft = textParam == null || textParam.getLabelValue() == null
                ? "" : textParam.getLabelValue();
        if (holder.textWatcher != null) holder.textInput.removeTextChangedListener(holder.textWatcher);
        if (!textDraft.equals(holder.textInput.getText().toString())) holder.textInput.setText(textDraft);
        holder.textInput.setEnabled(enabled);
        holder.textWatcher = new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) { }
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {
                textDraft = s.toString();
            }
            @Override public void afterTextChanged(Editable s) { }
        };
        holder.textInput.addTextChangedListener(holder.textWatcher);
        holder.textSend.setEnabled(enabled);
        final Device targetDevice = textDevice;
        final Param targetParam = textParam;
        holder.textSend.setOnClickListener(v -> sendModeText(holder, targetDevice, targetParam,
                holder.textInput.getText().toString()));
        holder.textPresets.removeAllViews();
        String[] presets = {"MERRY CHRISTMAS", "HAPPY NEW YEAR", "HAPPY BIRTHDAY", "Chúc mừng năm mới"};
        for (String preset : presets) {
            Button button = new Button(context);
            button.setText(preset);
            holder.textPresets.addView(button, new LinearLayout.LayoutParams(-1, -2));
            button.setEnabled(enabled);
            button.setOnClickListener(v -> sendModeText(holder, targetDevice, targetParam, preset));
        }
    }

    private void sendModeText(ModeViewHolder holder, Device textDevice, Param textParam, String value) {
        if (textDevice == null || textParam == null || TextUtils.isEmpty(value)) return;
        if (holder.progress.getVisibility() == View.VISIBLE) return;
        holder.progress.setVisibility(View.VISIBLE);
        holder.textSend.setEnabled(false);
        for (int i = 0; i < holder.textPresets.getChildCount(); i++)
            holder.textPresets.getChildAt(i).setEnabled(false);
        JsonObject paramBody = new JsonObject();
        paramBody.addProperty("Text", value);
        JsonObject body = new JsonObject();
        body.add(textDevice.getDeviceName(), paramBody);
        ((EspDeviceActivity) context).stopUpdateValueTask();
        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {
            private void finish(boolean success) {
                context.runOnUiThread(() -> {
                    holder.progress.setVisibility(View.GONE);
                    if (success) {
                        textParam.setLabelValue(value);
                        textDraft = value;
                        Toast.makeText(context, "Đã gửi chữ lên đèn", Toast.LENGTH_SHORT).show();
                    } else Toast.makeText(context, "Không thể gửi chữ", Toast.LENGTH_SHORT).show();
                    displayTextControls(holder, ((EspDeviceActivity) context).isNodeOnline());
                    ((EspDeviceActivity) context).startUpdateValueTask();
                });
            }
            @Override public void onSuccess(Bundle data) { finish(true); }
            @Override public void onResponseFailure(Exception exception) { finish(false); }
            @Override public void onNetworkFailure(Exception exception) { finish(false); }
        });
    }

    private void syncClock(ModeViewHolder holder) {
        holder.clockSync.setEnabled(false);
        holder.clockHint.setText("Đang đồng bộ giờ…");
        new Thread(() -> {
            try {
                new SmartLightWebClient(context, nodeId).syncTime();
                context.runOnUiThread(() -> {
                    holder.clockSync.setEnabled(true);
                    holder.clockHint.setText("Đã đồng bộ giờ từ điện thoại");
                });
            } catch (Exception e) {
                context.runOnUiThread(() -> {
                    holder.clockSync.setEnabled(true);
                    holder.clockHint.setText(e.getMessage());
                });
            }
        }).start();
    }

    private Device setupWithBarGap() {
        EspNode node = ((EspApplication) context.getApplicationContext()).nodeMap.get(nodeId);
        if (node == null || node.getDevices() == null) return null;
        for (Device candidate : node.getDevices()) {
            if (candidate.getParams() == null) continue;
            for (Param p : candidate.getParams()) {
                if ("Bar Gap".equals(p.getName())) return candidate;
            }
        }
        return null;
    }

    private Param barGapParam(Device setup) {
        if (setup == null) return null;
        for (Param p : setup.getParams()) if ("Bar Gap".equals(p.getName())) return p;
        return null;
    }

    private void displayGapOptions(ModeViewHolder holder, boolean canWrite) {
        holder.gapOptions.removeAllViews();
        Device setup = setupWithBarGap();
        Param gapParam = barGapParam(setup);
        if (gapParam == null) {
            TextView missing = new TextView(context);
            missing.setText("Tùy chọn này chưa có trên đèn");
            missing.setTextColor(0xFFA39DC8);
            holder.gapOptions.addView(missing);
            return;
        }
        boolean current = gapParam.getSwitchStatus();
        String[] labels = {"Liền kề", "Tách rời"};
        for (int i = 0; i < 2; i++) {
            final boolean gap = i == 1;
            boolean selected = current == gap;
            TextView choice = new TextView(context);
            choice.setText(labels[i]);
            choice.setGravity(android.view.Gravity.CENTER);
            choice.setTextSize(14);
            choice.setTypeface(null, Typeface.BOLD);
            choice.setTextColor(selected ? 0xFF2A1A00 : 0xFFF2EFFD);
            choice.setPadding(effectDp(8), effectDp(12), effectDp(8), effectDp(12));
            GradientDrawable background = new GradientDrawable();
            background.setColor(selected ? 0xFFFFB547 : 0xFF1E1A36);
            background.setCornerRadius(effectDp(12));
            background.setStroke(effectDp(1), selected ? 0xFFFFB547 : 0xFF3C3560);
            choice.setBackground(background);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 1);
            if (i == 1) lp.leftMargin = effectDp(10);
            holder.gapOptions.addView(choice, lp);
            choice.setContentDescription(labels[i] + (selected ? ", đang chọn" : ""));
            choice.setEnabled(canWrite && !selected);
            choice.setOnClickListener(v -> sendBarGap(holder, setup, gapParam, gap));
        }
    }

    private void sendBarGap(ModeViewHolder holder, Device setup, Param gapParam, boolean gap) {
        if (holder.progress.getVisibility() == View.VISIBLE) return;
        holder.progress.setVisibility(View.VISIBLE);
        for (int i = 0; i < holder.gapOptions.getChildCount(); i++)
            holder.gapOptions.getChildAt(i).setEnabled(false);
        JsonObject value = new JsonObject();
        value.addProperty(gapParam.getName(), gap);
        JsonObject body = new JsonObject();
        body.add(setup.getDeviceName(), value);
        ((EspDeviceActivity) context).stopUpdateValueTask();
        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {
            private void finish(boolean success) {
                context.runOnUiThread(() -> {
                    holder.progress.setVisibility(View.GONE);
                    if (success) gapParam.setSwitchStatus(gap);
                    else Toast.makeText(context, "Không thể đổi khoảng cách cột nhạc", Toast.LENGTH_SHORT).show();
                    displayGapOptions(holder, ((EspDeviceActivity) context).isNodeOnline());
                    ((EspDeviceActivity) context).startUpdateValueTask();
                });
            }
            @Override public void onSuccess(Bundle data) { finish(true); }
            @Override public void onResponseFailure(Exception exception) { finish(false); }
            @Override public void onNetworkFailure(Exception exception) { finish(false); }
        });
    }

    private void displayPaintBoard(ModeViewHolder holder, boolean canWrite) {
        PaintGridView board = holder.paintBoard;
        board.setOnChanged(null);
        if (paintHex != null) board.fromHex(paintHex);
        board.setBrush(paintBrush);
        board.setErasing(paintErasing);
        board.setOnChanged(() -> {
            paintHex = board.toHex();
            paintDirty = true;
        });
        board.setEnabled(canWrite && !paintSaving);
        holder.paintFill.setEnabled(canWrite && !paintSaving);
        holder.paintClear.setEnabled(canWrite && !paintSaving);
        holder.paintSend.setEnabled(canWrite && !paintSaving);
        holder.paintFill.setOnClickListener(v -> board.fill());
        holder.paintClear.setOnClickListener(v -> board.clear());
        holder.paintSend.setOnClickListener(v -> savePaint(holder));
        displayPaintPalette(holder);
        if (paintHex == null && !paintLoading) loadPaint(holder);
    }

    private void displayPaintPalette(ModeViewHolder holder) {
        final int[] colors = {0xFFFF3B3B, 0xFFFF9F1A, 0xFFFFE000, 0xFF35D96B, 0xFF00C0FF,
                0xFF3B6BFF, 0xFFB04BFF, 0xFFFF5FB0, 0xFFFFFFFF};
        holder.paintPalette.removeAllViews();
        for (int color : colors) {
            View swatch = new View(context);
            GradientDrawable shape = new GradientDrawable();
            shape.setColor(color);
            shape.setShape(GradientDrawable.OVAL);
            shape.setStroke(effectDp(paintBrush == color && !paintErasing ? 3 : 1),
                    paintBrush == color && !paintErasing ? 0xFFFFB547 : 0xFF3C3560);
            swatch.setBackground(shape);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(effectDp(36), effectDp(36));
            lp.rightMargin = effectDp(8);
            holder.paintPalette.addView(swatch, lp);
            swatch.setContentDescription(String.format(java.util.Locale.US, "Màu #%06X", color & 0xFFFFFF));
            swatch.setOnClickListener(v -> {
                paintBrush = color;
                paintErasing = false;
                holder.paintBoard.setBrush(color);
                displayPaintPalette(holder);
            });
        }
        TextView custom = new TextView(context);
        custom.setText("Màu khác");
        custom.setTextColor(0xFFF2EFFD);
        custom.setGravity(android.view.Gravity.CENTER);
        custom.setPadding(effectDp(10), 0, effectDp(10), 0);
        GradientDrawable customBg = new GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                new int[]{0xFFFF6060, 0xFFFFD45A, 0xFF65E3A2, 0xFF6F91FF});
        customBg.setCornerRadius(effectDp(18));
        boolean presetColor = false;
        for (int color : colors) if (paintBrush == color) presetColor = true;
        if (!presetColor && !paintErasing) {
            customBg.setColor(paintBrush);
            customBg.setStroke(effectDp(2), 0xFFFFB547);
        }
        LinearLayout.LayoutParams customLp = new LinearLayout.LayoutParams(-2, effectDp(36));
        customLp.rightMargin = effectDp(8);
        custom.setBackground(customBg);
        holder.paintPalette.addView(custom, customLp);
        custom.setOnClickListener(v -> showCustomPaintColor(holder));
        TextView eraser = new TextView(context);
        eraser.setText("Tẩy");
        eraser.setTextColor(paintErasing ? 0xFF2A1A00 : 0xFFF2EFFD);
        eraser.setGravity(android.view.Gravity.CENTER);
        eraser.setPadding(effectDp(12), 0, effectDp(12), 0);
        GradientDrawable background = new GradientDrawable();
        background.setColor(paintErasing ? 0xFFFFB547 : 0xFF1E1A36);
        background.setCornerRadius(effectDp(18));
        eraser.setBackground(background);
        holder.paintPalette.addView(eraser, new LinearLayout.LayoutParams(-2, effectDp(36)));
        eraser.setOnClickListener(v -> {
            paintErasing = true;
            holder.paintBoard.setErasing(true);
            displayPaintPalette(holder);
        });
    }

    private void showCustomPaintColor(ModeViewHolder holder) {
        LinearLayout content = new LinearLayout(context);
        content.setOrientation(LinearLayout.VERTICAL);
        content.setPadding(effectDp(20), effectDp(12), effectDp(20), 0);
        View preview = new View(context);
        LinearLayout.LayoutParams previewParams = new LinearLayout.LayoutParams(-1, effectDp(42));
        content.addView(preview, previewParams);
        int[] channels = {Color.red(paintBrush), Color.green(paintBrush), Color.blue(paintBrush)};
        String[] labels = {"Đỏ", "Lục", "Lam"};
        Runnable refresh = () -> preview.setBackgroundColor(Color.rgb(channels[0], channels[1], channels[2]));
        refresh.run();
        for (int i = 0; i < 3; i++) {
            final int channel = i;
            TextView label = new TextView(context);
            label.setText(labels[i]);
            content.addView(label);
            SeekBar slider = new SeekBar(context);
            slider.setMax(255);
            slider.setProgress(channels[i]);
            content.addView(slider);
            slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                    channels[channel] = progress;
                    refresh.run();
                }
                @Override public void onStartTrackingTouch(SeekBar seekBar) { }
                @Override public void onStopTrackingTouch(SeekBar seekBar) { }
            });
        }
        new AlertDialog.Builder(context).setTitle("Chọn màu vẽ")
                .setView(content)
                .setNegativeButton("Hủy", null)
                .setPositiveButton("Chọn", (dialog, which) -> {
                    paintBrush = Color.rgb(channels[0], channels[1], channels[2]);
                    paintErasing = false;
                    holder.paintBoard.setBrush(paintBrush);
                    displayPaintPalette(holder);
                }).show();
    }

    private void loadPaint(ModeViewHolder holder) {
        paintLoading = true;
        holder.paintHint.setText("Đang tải bảng vẽ từ đèn…");
        new Thread(() -> {
            try {
                String data = new SmartLightWebClient(context, nodeId).loadPaint();
                context.runOnUiThread(() -> {
                    paintLoading = false;
                    if (!paintDirty) {
                        paintHex = data;
                        holder.paintBoard.fromHex(data);
                    }
                    holder.paintHint.setText("Vẽ bằng cách chạm hoặc kéo. Nhấn Hiện lên đèn để gửi.");
                });
            } catch (Exception e) {
                context.runOnUiThread(() -> {
                    paintLoading = false;
                    holder.paintHint.setText(e.getMessage());
                });
            }
        }).start();
    }

    private void savePaint(ModeViewHolder holder) {
        if (paintSaving) return;
        String data = holder.paintBoard.toHex();
        paintHex = data;
        paintSaving = true;
        holder.paintSend.setEnabled(false);
        holder.paintBoard.setEnabled(false);
        holder.paintFill.setEnabled(false);
        holder.paintClear.setEnabled(false);
        holder.paintHint.setText("Đang gửi bảng vẽ…");
        new Thread(() -> {
            try {
                new SmartLightWebClient(context, nodeId).savePaint(data);
                context.runOnUiThread(() -> {
                    paintSaving = false;
                    paintDirty = false;
                    holder.paintSend.setEnabled(true);
                    holder.paintBoard.setEnabled(true);
                    holder.paintFill.setEnabled(true);
                    holder.paintClear.setEnabled(true);
                    holder.paintHint.setText("Đã hiện bảng vẽ trên đèn");
                });
            } catch (Exception e) {
                context.runOnUiThread(() -> {
                    paintSaving = false;
                    holder.paintSend.setEnabled(true);
                    holder.paintBoard.setEnabled(true);
                    holder.paintFill.setEnabled(true);
                    holder.paintClear.setEnabled(true);
                    holder.paintHint.setText(e.getMessage());
                    Toast.makeText(context, "Không thể gửi bảng vẽ", Toast.LENGTH_SHORT).show();
                });
            }
        }).start();
    }

    private String characterArt(String name) {
        switch (name) {
            case "Con chó": return "🐕";
            case "Ô tô": return "🚗";
            case "Tàu hỏa": return "🚂";
            case "Tuần lộc kéo xe": return "🦌";
            case "Ông già Noel": return "🎅";
            case "Cây thông": return "🎄";
            case "Người tuyết": return "⛄";
            case "Chim cánh cụt": return "🐧";
            case "Hoa đào": return "🌸";
            case "Hoa mai": return "🌼";
            case "Đèn lồng": return "🏮";
            case "Bánh chưng": return "🎁";
            default: return "✦";
        }
    }

    private void sendModeSelection(final ModeViewHolder holder, final Param modeParam,
                                   final Param target, final String option) {
        if (holder.progress.getVisibility() == View.VISIBLE) return;
        ((EspDeviceActivity) context).stopUpdateValueTask();
        holder.progress.setVisibility(View.VISIBLE);
        holder.tabs.setEnabled(false);
        holder.grid.setEnabled(false);
        for (int i = 0; i < holder.tabs.getChildCount(); i++) holder.tabs.getChildAt(i).setEnabled(false);
        for (int i = 0; i < holder.grid.getChildCount(); i++) {
            LinearLayout row = (LinearLayout) holder.grid.getChildAt(i);
            for (int j = 0; j < row.getChildCount(); j++) row.getChildAt(j).setEnabled(false);
        }
        JsonObject body = new JsonObject();
        JsonObject jsonParam = new JsonObject();
        jsonParam.addProperty(target.getName(), option);
        body.add(deviceName, jsonParam);
        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {
            @Override public void onSuccess(Bundle data) {
                context.runOnUiThread(() -> finishModeSelection(holder, modeParam, target, option, true));
            }
            @Override public void onResponseFailure(Exception exception) {
                context.runOnUiThread(() -> finishModeSelection(holder, modeParam, target, option, false));
            }
            @Override public void onNetworkFailure(Exception exception) {
                context.runOnUiThread(() -> finishModeSelection(holder, modeParam, target, option, false));
            }
        });
    }

    private void finishModeSelection(ModeViewHolder holder, Param modeParam, Param target,
                                     String option, boolean success) {
        if (success) {
            target.setLabelValue(option);
            if (target == characterParam) modeParam.setLabelValue("Nhân vật");
            else if (target == modeEffectParam) modeParam.setLabelValue("Hiệu ứng");
        } else {
            Toast.makeText(context, "Không thể đổi chế độ", Toast.LENGTH_SHORT).show();
        }
        ((EspDeviceActivity) context).startUpdateValueTask();
        displayModeSelector(holder, modeParam);
    }

    private int effectDp(int value) {
        return Math.round(value * context.getResources().getDisplayMetrics().density);
    }

    private String effectTitle(String value) {
        switch (value) {
            case "Static": return "Ánh sáng tĩnh";
            case "Breathing": return "Thở";
            case "Blink": return "Nhấp nháy";
            case "Rainbow Wave": return "Cầu vồng";
            case "Meteor": return "Sao băng";
            default: return value;
        }
    }

    private int[] effectColors(String value) {
        switch (value) {
            case "Breathing": case "Thở": return new int[]{0xFF132B55, 0xFF57C6FF, 0xFF132B55};
            case "Blink": case "Nhấp nháy": return new int[]{0xFF00A0FF, 0xFF14112A, 0xFF00A0FF};
            case "Rainbow Wave": case "Cầu vồng": return new int[]{0xFFFF6060, 0xFFFFD45A, 0xFF65E3A2, 0xFF6F91FF};
            case "Meteor": case "Sao băng": return new int[]{0xFF14112A, 0xFFECF8FF, 0xFF46BFFF, 0xFF14112A};
            case "Giáng sinh": return new int[]{0xFFD92132, 0xFF157B52, 0xFFD92132};
            case "Lửa": return new int[]{0xFF8A1800, 0xFFFF6B00, 0xFFFFCF55};
            case "Tuyết rơi": return new int[]{0xFF152C59, 0xFFE8F5FF, 0xFF6DADE8};
            case "Sóng": return new int[]{0xFF0B345D, 0xFF22B8E8, 0xFF0B345D};
            case "Pháo hoa": return new int[]{0xFFFF416E, 0xFFFFD447, 0xFF57DCD0};
            default: return new int[]{0xFFFFB547, 0xFFFFDC8D};
        }
    }

    private void displayEffects(final EffectViewHolder holder, final Param param) {
        holder.grid.removeAllViews();
        holder.progress.setVisibility(View.GONE);
        String current = param.getLabelValue();
        holder.current.setText(TextUtils.isEmpty(current) ? "Chọn hiệu ứng" : effectTitle(current));
        boolean canWrite = param.getProperties() != null
                && param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE)
                && ((EspDeviceActivity) context).isNodeOnline();
        holder.hint.setText(canWrite ? "Chạm một hiệu ứng để áp dụng" : "Đèn đang ngoại tuyến hoặc chỉ đọc");

        ArrayList<String> options = param.getValidStrings();
        for (int i = 0; i < options.size(); i += 2) {
            LinearLayout row = new LinearLayout(context);
            row.setOrientation(LinearLayout.HORIZONTAL);
            LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(-1, -2);
            rowParams.topMargin = effectDp(i == 0 ? 0 : 10);
            holder.grid.addView(row, rowParams);
            for (int j = i; j < Math.min(i + 2, options.size()); j++) {
                final String option = options.get(j);
                boolean selected = option.equals(current);
                MaterialCardView card = new MaterialCardView(context);
                card.setRadius(effectDp(14));
                card.setCardElevation(0);
                card.setCardBackgroundColor(Color.rgb(30, 26, 54));
                card.setStrokeWidth(effectDp(selected ? 2 : 1));
                card.setStrokeColor(selected ? Color.rgb(255, 181, 71) : Color.rgb(60, 53, 96));
                LinearLayout.LayoutParams cardParams = new LinearLayout.LayoutParams(0, -2, 1);
                if (j > i) cardParams.leftMargin = effectDp(10);
                row.addView(card, cardParams);

                LinearLayout content = new LinearLayout(context);
                content.setOrientation(LinearLayout.VERTICAL);
                content.setPadding(effectDp(9), effectDp(9), effectDp(9), effectDp(11));
                card.addView(content);
                View art = new View(context);
                GradientDrawable artBackground = new GradientDrawable(
                        GradientDrawable.Orientation.LEFT_RIGHT, effectColors(option));
                artBackground.setCornerRadius(effectDp(8));
                art.setBackground(artBackground);
                content.addView(art, new LinearLayout.LayoutParams(-1, effectDp(52)));
                TextView title = new TextView(context);
                title.setText(effectTitle(option));
                title.setTextColor(Color.rgb(242, 239, 253));
                title.setTextSize(13);
                title.setTypeface(null, Typeface.BOLD);
                title.setGravity(android.view.Gravity.CENTER);
                title.setMaxLines(2);
                LinearLayout.LayoutParams titleParams = new LinearLayout.LayoutParams(-1, effectDp(38));
                titleParams.topMargin = effectDp(5);
                content.addView(title, titleParams);
                card.setContentDescription(effectTitle(option) + (selected ? ", đang chọn" : ""));
                card.setEnabled(canWrite && !selected);
                card.setOnClickListener(v -> selectEffect(holder, param, option));
            }
        }
    }

    private void selectEffect(final EffectViewHolder holder, final Param param, final String option) {
        if (holder.progress.getVisibility() == View.VISIBLE) return;
        ((EspDeviceActivity) context).stopUpdateValueTask();
        holder.progress.setVisibility(View.VISIBLE);
        holder.grid.setEnabled(false);
        for (int i = 0; i < holder.grid.getChildCount(); i++) {
            LinearLayout row = (LinearLayout) holder.grid.getChildAt(i);
            for (int j = 0; j < row.getChildCount(); j++) row.getChildAt(j).setEnabled(false);
        }
        JsonObject jsonParam = new JsonObject();
        JsonObject body = new JsonObject();
        jsonParam.addProperty(param.getName(), option);
        body.add(deviceName, jsonParam);
        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {
            @Override public void onSuccess(Bundle data) {
                context.runOnUiThread(() -> finishEffectSelection(holder, param, option, true));
            }
            @Override public void onResponseFailure(Exception exception) {
                context.runOnUiThread(() -> finishEffectSelection(holder, param, option, false));
            }
            @Override public void onNetworkFailure(Exception exception) {
                context.runOnUiThread(() -> finishEffectSelection(holder, param, option, false));
            }
        });
    }

    private void finishEffectSelection(EffectViewHolder holder, Param param, String option, boolean success) {
        if (success) param.setLabelValue(option);
        else Toast.makeText(context, "Không thể đổi hiệu ứng", Toast.LENGTH_SHORT).show();
        ((EspDeviceActivity) context).startUpdateValueTask();
        displayEffects(holder, param);
    }

    private void displaySpinner(final ParamViewHolder paramViewHolder, final Param param, final int position) {

        paramViewHolder.rlUiTypeSlider.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeSwitch.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeLabel.setVisibility(View.GONE);
        paramViewHolder.rlPalette.setVisibility(View.GONE);
        paramViewHolder.rlUiTypeDropDown.setVisibility(View.VISIBLE);

        paramViewHolder.tvSpinnerName.setText(param.getName());
        paramViewHolder.spinner.setVisibility(View.VISIBLE);

        paramViewHolder.spinner.setEnabled(false);
        paramViewHolder.spinner.setOnItemSelectedListener(null);

        final String dataType = param.getDataType();

        if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("string"))) {

            if (param.getValidStrings() != null && param.getValidStrings().size() > 0) {

                ArrayList<String> spinnerValues = new ArrayList<>();
                spinnerValues.addAll(param.getValidStrings());
                ArrayAdapter<String> dataAdapter = new ArrayAdapter<String>(context, android.R.layout.simple_spinner_item, spinnerValues);
                dataAdapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
                paramViewHolder.spinner.setAdapter(dataAdapter);
                boolean isValueFound = false;
                String value = param.getLabelValue();

                for (int i = 0; i < param.getValidStrings().size(); i++) {

                    if (!TextUtils.isEmpty(value)) {

                        if (value.equals(param.getValidStrings().get(i))) {
                            isValueFound = true;
                            paramViewHolder.spinner.setSelection(i, false);
                            paramViewHolder.spinner.setTag(R.id.position, i);
                            break;
                        }
                    }
                }

                if (!isValueFound) {
                    spinnerValues.add(0, "");
                    paramViewHolder.spinner.setSelection(0, false);
                    paramViewHolder.spinner.setTag(R.id.position, 0);
                    dataAdapter.notifyDataSetChanged();
                    String strInvalidValue = "" + value + " (" + context.getString(R.string.invalid) + ")";
                    paramViewHolder.tvSpinnerValue.setText(strInvalidValue);
                    paramViewHolder.tvSpinnerValue.setVisibility(View.VISIBLE);
                } else {
                    paramViewHolder.tvSpinnerValue.setVisibility(View.GONE);
                }
            }
        } else if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("int")
                || dataType.equalsIgnoreCase("integer"))) {

            int sliderValue = (int) param.getValue();
            int max = param.getMaxBounds();
            int min = param.getMinBounds();
            int stepCount = (int) param.getStepCount();
            if (stepCount == 0) {
                stepCount = 1;
            }

            ArrayList<String> spinnerValues = new ArrayList<>();
            for (int i = min; i <= max; i = i + stepCount) {
                spinnerValues.add(String.valueOf(i));
            }

            if (spinnerValues.size() > 0) {

                ArrayAdapter<String> dataAdapter = new ArrayAdapter<String>(context, android.R.layout.simple_spinner_item, spinnerValues);
                dataAdapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
                paramViewHolder.spinner.setAdapter(dataAdapter);

                if (sliderValue < min) {

                    paramViewHolder.spinner.setSelection(0);
                    paramViewHolder.spinner.setTag(R.id.position, 0);

                } else if (sliderValue > max) {

                    int lastPosition = spinnerValues.size() - 1;
                    paramViewHolder.spinner.setSelection(lastPosition);
                    paramViewHolder.spinner.setTag(R.id.position, lastPosition);

                } else {

                    boolean isValueFound = false;
                    for (int i = 0; i < spinnerValues.size(); i++) {

                        String value = spinnerValues.get(i);
                        int intValue = Integer.parseInt(value);

                        if (sliderValue == intValue) {
                            isValueFound = true;
                            paramViewHolder.spinner.setSelection(i, false);
                            paramViewHolder.spinner.setTag(R.id.position, i);
                            break;
                        }
                    }

                    if (!isValueFound) {
                        spinnerValues.add(0, "");
                        paramViewHolder.spinner.setSelection(0, false);
                        paramViewHolder.spinner.setTag(R.id.position, 0);
                        dataAdapter.notifyDataSetChanged();
                        String strInvalidValue = "" + sliderValue + " (" + context.getString(R.string.invalid) + ")";
                        paramViewHolder.tvSpinnerValue.setText(strInvalidValue);
                        paramViewHolder.tvSpinnerValue.setVisibility(View.VISIBLE);
                    } else {
                        paramViewHolder.tvSpinnerValue.setVisibility(View.GONE);
                    }
                }
            } else {
                // Displayed label for this condition.
            }
        }

        if (param.getProperties().contains(AppConstants.KEY_PROPERTY_WRITE) && ((EspDeviceActivity) context).isNodeOnline()) {

            paramViewHolder.spinner.setSpinnerEventsListener(new EspDropDown.OnSpinnerEventsListener() {

                @Override
                public void onSpinnerOpened(Spinner spin) {
                    ((EspDeviceActivity) context).stopUpdateValueTask();
                }

                @Override
                public void onSpinnerClosed(Spinner spin) {
                    ((EspDeviceActivity) context).startUpdateValueTask();
                }
            });

            paramViewHolder.spinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {

                @Override
                public void onItemSelected(AdapterView<?> parent, View view, final int pos, long id) {

                    Log.d(TAG, "Dropdown list item clicked position :  " + paramViewHolder.spinner.getTag(R.id.position));

                    if ((int) paramViewHolder.spinner.getTag(R.id.position) != pos) {

                        final String newValue = parent.getItemAtPosition(pos).toString();
                        paramViewHolder.spinner.setVisibility(View.GONE);
                        paramViewHolder.progressBarSpinner.setVisibility(View.VISIBLE);

                        ((EspDeviceActivity) context).stopUpdateValueTask();

                        JsonObject jsonParam = new JsonObject();
                        JsonObject body = new JsonObject();

                        if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("string"))) {

                            jsonParam.addProperty(param.getName(), newValue);

                        } else if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("int")
                                || dataType.equalsIgnoreCase("integer"))) {

                            jsonParam.addProperty(param.getName(), Integer.parseInt(newValue));
                        }
                        body.add(deviceName, jsonParam);

                        networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                            @Override
                            public void onSuccess(Bundle data) {

                                context.runOnUiThread(new Runnable() {
                                    @Override
                                    public void run() {

                                        paramViewHolder.progressBarSpinner.setVisibility(View.GONE);
                                        paramViewHolder.spinner.setVisibility(View.VISIBLE);
                                        paramViewHolder.spinner.setTag(R.id.position, pos);

                                        if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("string"))) {

                                            params.get(position).setLabelValue(newValue);
                                            paramViewHolder.tvSpinnerValue.setVisibility(View.GONE);

                                        } else if (!TextUtils.isEmpty(dataType) && (dataType.equalsIgnoreCase("int")
                                                || dataType.equalsIgnoreCase("integer"))) {

                                            params.get(position).setValue(Integer.parseInt(newValue));
                                            paramViewHolder.tvSpinnerValue.setVisibility(View.GONE);
                                        }

                                        ((EspDeviceActivity) context).startUpdateValueTask();
                                    }
                                });
                            }

                            @Override
                            public void onResponseFailure(Exception exception) {

                                context.runOnUiThread(new Runnable() {
                                    @Override
                                    public void run() {
                                        paramViewHolder.progressBarSpinner.setVisibility(View.GONE);
                                        paramViewHolder.spinner.setVisibility(View.VISIBLE);
                                        ((EspDeviceActivity) context).startUpdateValueTask();
                                    }
                                });
                            }

                            @Override
                            public void onNetworkFailure(Exception exception) {

                                context.runOnUiThread(new Runnable() {
                                    @Override
                                    public void run() {
                                        paramViewHolder.progressBarSpinner.setVisibility(View.GONE);
                                        paramViewHolder.spinner.setVisibility(View.VISIBLE);
                                        ((EspDeviceActivity) context).startUpdateValueTask();
                                    }
                                });
                            }
                        });
                    }
                }

                @Override
                public void onNothingSelected(AdapterView<?> parent) {
                }
            });
            paramViewHolder.spinner.setEnabled(true);

        } else {
            paramViewHolder.spinner.setOnItemSelectedListener(null);
        }
    }

    private void askForNewValue(final ParamViewHolder paramViewHolder, final Param param, final int position) {

        final AlertDialog.Builder builder = new AlertDialog.Builder(context);
        LayoutInflater inflater = context.getLayoutInflater();
        final View dialogView = inflater.inflate(R.layout.dialog_attribute, null);
        builder.setView(dialogView);

        final EditText etAttribute = dialogView.findViewById(R.id.et_attr_value);

        if (!TextUtils.isEmpty(param.getDataType())) {

            String dataType = param.getDataType();

            if (dataType.equalsIgnoreCase("int")
                    || dataType.equalsIgnoreCase("integer")) {

                etAttribute.setInputType(InputType.TYPE_CLASS_NUMBER);

            } else if (dataType.equalsIgnoreCase("float")
                    || dataType.equalsIgnoreCase("double")) {

                etAttribute.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL);

            } else if (dataType.equalsIgnoreCase("string")) {

                etAttribute.setInputType(InputType.TYPE_CLASS_TEXT);

                if (param.getParamType() != null && param.getParamType().equals(AppConstants.PARAM_TYPE_NAME)) {
                    etAttribute.setFilters(new InputFilter[]{new InputFilter.LengthFilter(32)});
                }
            }
        }

        if (!TextUtils.isEmpty(param.getLabelValue())) {
            etAttribute.setText(param.getLabelValue());
            etAttribute.setSelection(etAttribute.getText().length());
            etAttribute.requestFocus();
        }

        builder.setPositiveButton(R.string.btn_ok, new DialogInterface.OnClickListener() {

            @Override
            public void onClick(DialogInterface dialog, int which) {

                String dataType = param.getDataType();
                final String value = etAttribute.getText().toString();

                if (params.get(position).getParamType() != null && params.get(position).getParamType().equals(AppConstants.PARAM_TYPE_NAME)) {

                    if (TextUtils.isEmpty(value)) {
                        Toast.makeText(context, context.getString(R.string.error_device_name_empty), Toast.LENGTH_SHORT).show();
                        return;
                    }
                }

                ((EspDeviceActivity) context).stopUpdateValueTask();

                JsonObject jsonParam = new JsonObject();
                JsonObject body = new JsonObject();

                if (dataType.equalsIgnoreCase("bool")
                        || dataType.equalsIgnoreCase("boolean")) {

                    if (!TextUtils.isEmpty(value)) {

                        if (value.equalsIgnoreCase("true") || value.equalsIgnoreCase("false")
                                || value.equalsIgnoreCase("0") || value.equalsIgnoreCase("1")) {

                            boolean isOn = false;

                            if (value.equalsIgnoreCase("true") || value.equalsIgnoreCase("1")) {
                                isOn = true;
                            }

                            paramViewHolder.btnEdit.setVisibility(View.GONE);
                            paramViewHolder.progressBar.setVisibility(View.VISIBLE);

                            jsonParam.addProperty(param.getName(), isOn);
                            body.add(deviceName, jsonParam);

                            final boolean finalIsOn = isOn;
                            networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                                @Override
                                public void onSuccess(Bundle data) {

                                    context.runOnUiThread(new Runnable() {

                                        @Override
                                        public void run() {

                                            paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                            paramViewHolder.progressBar.setVisibility(View.GONE);

                                            if (finalIsOn) {

                                                paramViewHolder.tvLabelValue.setText("true");
                                                params.get(position).setLabelValue("true");

                                            } else {
                                                paramViewHolder.tvLabelValue.setText("false");
                                                params.get(position).setLabelValue("false");
                                            }
                                            ((EspDeviceActivity) context).startUpdateValueTask();
                                        }
                                    });
                                }

                                @Override
                                public void onResponseFailure(Exception exception) {

                                    context.runOnUiThread(new Runnable() {

                                        @Override
                                        public void run() {

                                            paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                            paramViewHolder.progressBar.setVisibility(View.GONE);
                                            paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                            ((EspDeviceActivity) context).startUpdateValueTask();
                                        }
                                    });
                                }

                                @Override
                                public void onNetworkFailure(Exception exception) {

                                    context.runOnUiThread(new Runnable() {

                                        @Override
                                        public void run() {

                                            paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                            paramViewHolder.progressBar.setVisibility(View.GONE);
                                            paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                            ((EspDeviceActivity) context).startUpdateValueTask();
                                        }
                                    });
                                }
                            });

                        } else {

                            dialog.dismiss();
                            Toast.makeText(context, R.string.enter_valid_value, Toast.LENGTH_SHORT).show();
                        }
                    } else {

                        dialog.dismiss();
                        Toast.makeText(context, R.string.enter_valid_value, Toast.LENGTH_SHORT).show();
                    }

                } else if (dataType.equalsIgnoreCase("int")
                        || dataType.equalsIgnoreCase("integer")) {

                    int newValue = Integer.valueOf(value);
                    jsonParam.addProperty(param.getName(), newValue);
                    body.add(deviceName, jsonParam);

                    networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                        @Override
                        public void onSuccess(Bundle data) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(value);
                                    params.get(position).setLabelValue(value);
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }

                        @Override
                        public void onResponseFailure(Exception exception) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }

                        @Override
                        public void onNetworkFailure(Exception exception) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }
                    });

                } else if (dataType.equalsIgnoreCase("float")
                        || dataType.equalsIgnoreCase("double")) {

                    float newValue = Float.valueOf(value);
                    jsonParam.addProperty(param.getName(), newValue);
                    body.add(deviceName, jsonParam);

                    networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                        @Override
                        public void onSuccess(Bundle data) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(value);
                                    params.get(position).setLabelValue(value);
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }

                        @Override
                        public void onResponseFailure(Exception exception) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }

                        @Override
                        public void onNetworkFailure(Exception exception) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }
                    });

                } else {

                    jsonParam.addProperty(param.getName(), value);
                    body.add(deviceName, jsonParam);

                    networkApiManager.updateParamValue(nodeId, body, new ApiResponseListener() {

                        @Override
                        public void onSuccess(Bundle data) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {

                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(value);
                                    params.get(position).setLabelValue(value);

                                    if (params.get(position).getParamType() != null && params.get(position).getParamType().equals(AppConstants.PARAM_TYPE_NAME)) {
                                        ((EspDeviceActivity) context).updateDeviceNameInTitle(value);
                                    }
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }

                        @Override
                        public void onResponseFailure(Exception exception) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }

                        @Override
                        public void onNetworkFailure(Exception exception) {

                            context.runOnUiThread(new Runnable() {

                                @Override
                                public void run() {
                                    paramViewHolder.btnEdit.setVisibility(View.VISIBLE);
                                    paramViewHolder.progressBar.setVisibility(View.GONE);
                                    paramViewHolder.tvLabelValue.setText(param.getLabelValue());
                                    ((EspDeviceActivity) context).startUpdateValueTask();
                                }
                            });
                        }
                    });
                }
            }
        });

        builder.setNegativeButton(R.string.btn_cancel, new DialogInterface.OnClickListener() {

            @Override
            public void onClick(DialogInterface dialog, int which) {

                dialog.dismiss();
            }
        });

        AlertDialog alertDialog = builder.create();
        alertDialog.show();
    }

    static class ModeViewHolder extends RecyclerView.ViewHolder {
        TextView current, gridTitle, paintHint, clockHint;
        LinearLayout tabs, grid, gapSection, gapOptions, paintSection, paintPalette,
                clockSection, imageSection, textSection, textPresets;
        PaintGridView paintBoard;
        Button paintFill, paintClear, paintSend, clockSync, imagePick, textSend;
        EditText textInput;
        TextWatcher textWatcher;
        ProgressBar progress;

        ModeViewHolder(View itemView) {
            super(itemView);
            current = itemView.findViewById(R.id.mode_current);
            gridTitle = itemView.findViewById(R.id.mode_grid_title);
            tabs = itemView.findViewById(R.id.mode_tabs);
            grid = itemView.findViewById(R.id.mode_grid);
            gapSection = itemView.findViewById(R.id.mode_gap_section);
            gapOptions = itemView.findViewById(R.id.mode_gap_options);
            paintSection = itemView.findViewById(R.id.mode_paint_section);
            paintBoard = itemView.findViewById(R.id.mode_paint_board);
            paintPalette = itemView.findViewById(R.id.mode_paint_palette);
            paintFill = itemView.findViewById(R.id.mode_paint_fill);
            paintClear = itemView.findViewById(R.id.mode_paint_clear);
            paintSend = itemView.findViewById(R.id.mode_paint_send);
            paintHint = itemView.findViewById(R.id.mode_paint_hint);
            clockSection = itemView.findViewById(R.id.mode_clock_section);
            clockSync = itemView.findViewById(R.id.mode_clock_sync);
            clockHint = itemView.findViewById(R.id.mode_clock_hint);
            imageSection = itemView.findViewById(R.id.mode_image_section);
            imagePick = itemView.findViewById(R.id.mode_image_pick);
            textSection = itemView.findViewById(R.id.mode_text_section);
            textPresets = itemView.findViewById(R.id.mode_text_presets);
            textInput = itemView.findViewById(R.id.mode_text_input);
            textSend = itemView.findViewById(R.id.mode_text_send);
            progress = itemView.findViewById(R.id.mode_progress);
        }
    }

    static class EffectViewHolder extends RecyclerView.ViewHolder {
        TextView current, hint;
        LinearLayout grid;
        ProgressBar progress;

        EffectViewHolder(View itemView) {
            super(itemView);
            current = itemView.findViewById(R.id.effect_current);
            hint = itemView.findViewById(R.id.effect_hint);
            grid = itemView.findViewById(R.id.effect_grid);
            progress = itemView.findViewById(R.id.effect_progress);
        }
    }

    static class ParamViewHolder extends RecyclerView.ViewHolder {

        ImageView ivSliderStart, ivSliderEnd;
        TickSeekBar intSlider, floatSlider;
        SwitchCompat toggleSwitch;
        TextView tvSliderName, tvSwitchName, tvSwitchStatus, tvLabelName, tvLabelValue, tvLabelPalette,
                tvSpinnerName, tvSpinnerValue, tvTriggerName;
        RelativeLayout rlUiTypeSlider, rlUiTypeSwitch, rlUiTypeLabel, rlPalette, rlUiTypeDropDown, rlUiTypeTrigger;
        TextView btnEdit;
        ContentLoadingProgressBar progressBar, progressBarSpinner;
        PaletteBar paletteBar;
        EspDropDown spinner;
        TapHoldUpButton btnTrigger;

        public ParamViewHolder(View itemView) {
            super(itemView);

            ivSliderStart = itemView.findViewById(R.id.iv_slider_start);
            ivSliderEnd = itemView.findViewById(R.id.iv_slider_end);
            intSlider = itemView.findViewById(R.id.card_int_slider);
            floatSlider = itemView.findViewById(R.id.card_float_slider);
            toggleSwitch = itemView.findViewById(R.id.card_switch);
            tvSliderName = itemView.findViewById(R.id.slider_name);
            tvSwitchName = itemView.findViewById(R.id.switch_name);
            tvSwitchStatus = itemView.findViewById(R.id.tv_switch_status);
            tvLabelName = itemView.findViewById(R.id.tv_label_name);
            tvLabelValue = itemView.findViewById(R.id.tv_label_value);
            tvLabelPalette = itemView.findViewById(R.id.palette_name);
            tvSpinnerName = itemView.findViewById(R.id.tv_spinner_name);
            tvSpinnerValue = itemView.findViewById(R.id.tv_spinner_value);
            tvTriggerName = itemView.findViewById(R.id.tv_trigger_name);
            btnEdit = itemView.findViewById(R.id.btn_edit);
            progressBar = itemView.findViewById(R.id.progress_indicator);
            progressBarSpinner = itemView.findViewById(R.id.progress_indicator_spinner);
            rlUiTypeSlider = itemView.findViewById(R.id.rl_card_slider);
            rlUiTypeSwitch = itemView.findViewById(R.id.rl_card_switch);
            rlUiTypeLabel = itemView.findViewById(R.id.rl_card_label);
            rlPalette = itemView.findViewById(R.id.rl_card_palette);
            rlUiTypeDropDown = itemView.findViewById(R.id.rl_card_drop_down);
            rlUiTypeTrigger = itemView.findViewById(R.id.rl_card_trigger);
            paletteBar = itemView.findViewById(R.id.rl_palette);
            spinner = itemView.findViewById(R.id.card_spinner);
            btnTrigger = itemView.findViewById(R.id.btn_trigger);
        }
    }

    static class HueViewHolder extends RecyclerView.ViewHolder {

        ColorPicker colorPickerView;

        public HueViewHolder(View itemView) {
            super(itemView);
            colorPickerView = itemView.findViewById(R.id.hue_color_picker);
        }
    }

    static class SwitchViewHolder extends RecyclerView.ViewHolder {

        ImageView ivSwitch;

        public SwitchViewHolder(View itemView) {
            super(itemView);
            ivSwitch = itemView.findViewById(R.id.iv_switch);
        }
    }
}
